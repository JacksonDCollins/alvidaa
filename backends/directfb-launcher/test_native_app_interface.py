"""Check callback signatures, scalar returns, and compiler vtable ordering.

The temporary DirectFB header is a pointer-only test double, not a vendor ABI.
No native service is loaded or contacted by these tests.
"""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
# Independent expected slot order, recovered from the two shipped clients.
CALLBACKS = [
    ('onRunning', 'ss'), ('onDestroy', 'ss'), ('onDestroyEx', 'ss'),
    ('onSuspend', 'ss'), ('onSuspendEx', 'ss'), ('onResume', 'ss'),
    ('onResumeEx', 'ss'), ('onSTRSuspending', 'su'), ('onSTRSuspend', 'su'),
    ('onSTRResume', 'sr'), ('onSTRResuming', 'sr'), ('onGetFocus', ''),
    ('onLostFocus', ''), ('onResourceReady', ''), ('onReleaseResource', ''),
    ('onUIAppStatusNotify', 'ss'), ('notifyAppEventMessage', 'sss'),
    ('onKeyEvent', 'p'), ('getName', None), ('onGetAppStatus', 'sss'),
    ('notifyClientSuspend', 's'), ('notifyClientReady', 's'),
]


def fixture_source():
    declarations, calls = [], []
    types = {'s': 'std::string', 'u': 'APMSuspendReason_t',
             'r': 'APMResumeReason_t', 'p': 'DFBInputEvent*'}
    for slot, (name, signature) in enumerate(CALLBACKS, 2):
        if signature is None:
            declarations.append('std::string getName() override { return "fixture"; }')
            calls.append('assert(api.getName() == "fixture");')
            continue
        params, checks, args = [], [], []
        for i, kind in enumerate(signature):
            param = 'arg' + str(i)
            value = ('"value' + str(i) + '"' if kind == 's' else
                     '&event' if kind == 'p' else
                     'static_cast<' + types[kind] + '>(93)')
            params.append(types[kind] + ' ' + param)
            checks.append('assert(' + param + ' == ' + value + ');')
            args.append(value)
        declarations.append('int ' + name + '(' + ','.join(params) + ') override {' +
                            ''.join(checks) + ' return ' + str(slot) + '; }')
        calls.append('assert(api.' + name + '(' + ','.join(args) + ') == ' + str(slot) + ');')
    return '''#include "native_app_interface.hpp"
#include <cassert>
using namespace hs::appmanager;
static DFBInputEvent event;
static bool destroyed=false;
struct Fixture final : AppInterface {
    ~Fixture() override { destroyed=true; }
''' + '\n'.join(declarations) + '''
};
int main() {
    AppInterface* owned=new Fixture;
    AppInterface& api=*owned;
''' + '\n'.join(calls) + '''
    delete owned;
    assert(destroyed);
}
'''


class NativeAppInterfaceTests(unittest.TestCase):
    def test_callback_signatures_returns_and_vtable(self):
        compiler = shutil.which('g++')
        if not compiler:
            self.skipTest('g++ required for C++ callback ABI fixture')
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / 'directfb.h').write_text('typedef struct { int unused; } DFBInputEvent;\n')
            (root / 'fixture.cpp').write_text(fixture_source())
            dump = root / 'layout.txt'
            result = subprocess.run([
                compiler, '-std=c++11', '-O0', '-Wall', '-Wextra', '-Werror',
                '-I' + str(root), '-I' + str(HERE), '-fdump-lang-class=' + str(dump),
                str(root / 'fixture.cpp'), '-o', str(root / 'fixture'),
            ], capture_output=True, text=True, timeout=30)
            self.assertEqual(result.returncode, 0, result.stderr)
            subprocess.run([str(root / 'fixture')], check=True, timeout=5)
            layout = dump.read_text().split('Vtable for Fixture\n', 1)[1].split('\n\n', 1)[0]
            self.assertIn('26 entries', layout)
            actual = [line.rsplit('Fixture::', 1)[1].rstrip(')')
                      for line in layout.splitlines() if '))Fixture::' in line]
            self.assertEqual(actual, ['~Fixture', '~Fixture'] + [name for name, _ in CALLBACKS])


if __name__ == '__main__':
    unittest.main()
