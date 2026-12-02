"""Strict C++11 synthetic browser transport, receipts and empty production registry."""
import json
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent


class NativeBrowserProfileTests(unittest.TestCase):
    def test_entry_reply_line_limits(self):
        source = (HERE / 'native_replacement.cpp').read_text()
        expression = source.split('}else if(line.size()<', 1)[1].split(')line+=bytes[i];', 1)[0]
        fixture = '''#include <cassert>
#include <string>
#include "native_browser_profile.hpp"
bool accepts(const std::string& packet, bool model_service=true) {
    std::string line;
    for(char c:packet) {
        if(line.size()<LIMIT) line+=c; else return false;
    }
    return true;
}
int main() {
    assert(accepts("model-app-reply 1 1 "+std::string(1024,'a')));
    assert(accepts("model-profile-app-reply 1 app:9001 1 "+std::string(8192,'a')));
    assert(!accepts("model-app-reply 1 1 "+std::string(8352,'a')));
    assert(!accepts("model-profile-app-reply 1 app:9001 1 "+std::string(8352,'a')));
    assert(!accepts("model-app-replyX "+std::string(200,'a')));
    assert(!accepts("model-snapshot "+std::string(200,'a')));
    assert(!accepts("model-app-reply 1 1 "+std::string(200,'a'), false));
    assert(accepts("model-launch 1 100 98 "+std::string(24000,'a')));
    assert(!accepts("model-launch 1 100 98 "+std::string(24832,'a')));
    assert(!accepts("model-launch 1 100 98 "+std::string(200,'a'), false));
}
'''.replace('LIMIT', expression)
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('C++ compiler required')
        with tempfile.TemporaryDirectory() as directory:
            cpp = Path(directory) / 'limits.cpp'
            binary = Path(directory) / 'limits'
            cpp.write_text(fixture)
            build = subprocess.run([compiler, '-std=c++11', '-Wall', '-Wextra', '-Werror', '-I', str(HERE),
                                    str(cpp), '-o', str(binary)], capture_output=True, text=True, timeout=30)
            self.assertEqual(build.returncode, 0, build.stderr)
            subprocess.run([str(binary)], check=True, timeout=5)

    def test_native_browser_profile_transport(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('C++ compiler required')
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'native_browser_profile_tests'
            build = subprocess.run([
                compiler, '-std=c++11', '-Wall', '-Wextra', '-Werror', '-pthread',
                '-I' + str(HERE), str(HERE / 'native_browser_profile_tests.cpp'),
                '-ldl', '-o', str(binary)], capture_output=True, text=True, timeout=30)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(binary)], capture_output=True, text=True, timeout=5)
            self.assertEqual(run.returncode, 0, run.stderr)
            rows = [json.loads(line) for line in run.stdout.splitlines()]
            payload = next(row['payload'] for row in rows if row['stage'] == 'test-launch')
            self.assertEqual(payload, {
                'id': '9001', 'name': 'browser', 'pid': '206', 'appType': 'browserType',
                'url': 'https://synthetic.invalid/app', 'type': 'store', 'resolution': '1080P',
                'reason': 4, 'option': {'resolution': '1080P', 'startby': '',
                    'AppConfigs': '{"synthetic":true}\n', 'appStartTime': 100,
                    'grayURL': '', 'preload': 0},
                'issuer': '', 'isGameApp': False, 'ExitBy': '', 'starttime': payload['starttime']})
            self.assertGreater(payload['starttime'], 0)
            # native-model-refused is a route-free diagnostic by design
            # (native_model_service.hpp refuse): fixed op/reason literals only.
            native = [row for row in rows if row['stage'].startswith('native-') and row['stage'] != 'native-model-refused']
            self.assertTrue(native)
            for row in native[:-1]:
                self.assertEqual(row['route'], 'app:9001')
                self.assertEqual(row['generation'], 1)
            self.assertNotIn('route', native[-1])  # genuine owned continuation to default Plex
            snapshots = [row for row in native[:-1] if row['stage'] == 'native-model-snapshot']
            self.assertFalse(snapshots[0]['policy'])
            self.assertFalse(snapshots[0]['appPolicy']['privacy'])
            for row in snapshots[1:]:
                self.assertTrue(row['policy'])
                evidence = row['appPolicy']
                self.assertEqual(evidence['route'], row['route'])
                self.assertEqual(evidence['generation'], row['generation'])
                self.assertEqual(evidence['revision'], row['revision'])
                self.assertEqual(evidence['profileSha256'], 'a' * 64)
                self.assertTrue(all(evidence[k] for k in ('privacy', 'consent', 'resources', 'ownership', 'profile')))
            submitted = next(row for row in native if row['stage'] == 'native-model-submitted')
            self.assertTrue(any(row['stage'] == 'native-model-event' and row['request'] == submitted['request']
                                and row['kind'] == 2 and row['code'] == 0 for row in native))
            self.assertEqual(sum(row['stage'] == 'native-app-replied' for row in native), 1)
            self.assertEqual(sum(row['stage'] == 'native-exit-submitted' for row in native), 1)

    def test_entry_profile_wiring_syntax_only(self):
        # Host substitutes validate all caller branches, NOT ARM/Boost/DFB ABI.
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('C++ compiler required')
        source = '\n'.join(line for line in (HERE / 'native_replacement.cpp').read_text().splitlines()
                           if not line.startswith('static_assert(sizeof'))
        header = (HERE / 'emulator/include/directfb.h').read_text()
        header = header.replace('typedef union {int clazz;',
            'enum {DIEF_KEYCODE=8,DIET_KEYPRESS=1,DIET_KEYRELEASE=2,DFEC_INPUT=2,DICAPS_KEYS=1,DFB_TRUE=1};\n'
            'struct DFBInputEvent {int type,key_symbol,key_code,key_id,flags;};\n'
            'typedef union {int clazz;struct DFBInputEvent input;')
        header = header.replace('struct IDirectFB {',
            'struct IDirectFB {DFBResult (*Release)(IDirectFB*);'
            'DFBResult (*CreateInputEventBuffer)(IDirectFB*,int,int,IDirectFBEventBuffer**);')
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / 'entry.cpp').write_text(source)
            (root / 'directfb.h').write_text(header)
            (root / 'boost').mkdir()
            (root / 'boost/shared_ptr.hpp').write_text('#include <memory>\nnamespace boost { using std::shared_ptr; }\n')
            for defines in ([], ['-DALVIDAA_FMTV'], ['-DALVIDAA_FMTV', '-DALVIDAA_NATIVE_UI']):
                with self.subTest(defines=defines):
                    build = subprocess.run([compiler, '-std=c++11', '-Wall', '-Wextra', '-Werror',
                        '-pthread', '-fsyntax-only', '-I' + directory, '-I' + str(HERE),
                        *defines, str(root / 'entry.cpp')], capture_output=True, text=True, timeout=30)
                    self.assertEqual(build.returncode, 0, build.stderr)
