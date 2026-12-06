"""CLI admission tests: subprocess execution and device/file reads are blocked."""
import hashlib
import json
import runpy
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

RUNNER = Path(__file__).with_name('run-fmtv.py')


class PackagingReached(BaseException):
    pass


class NavigationCliTests(unittest.TestCase):
    def run_cli(self, flags, native=True):
        receipt = {'ui': 'native-alvidaa' if native else 'free-my-tv', 'sceneOpcodes': 8,
                   'sha256': hashlib.sha256(b'').hexdigest()}

        def read_text(path, *args, **kwargs):
            if str(path) == '/proc/meminfo':
                return 'MemAvailable: 8388608 kB\n'
            if path.name == 'build.json':
                return json.dumps(receipt)
            raise AssertionError('unexpected file read: ' + str(path))

        run_path = runpy.run_path

        def load_module(path, *args, **kwargs):
            if Path(path).name == 'check_cxx_abi.py':
                return {'check_abi': lambda candidate: {'candidateSha256': receipt['sha256']}}
            return run_path(path, *args, **kwargs)

        with patch('runpy.run_path', side_effect=load_module), \
                patch.object(sys, 'argv', [str(RUNNER), *flags]), \
                patch('shutil.disk_usage', return_value=SimpleNamespace(free=16 * 1024**3)), \
                patch.object(Path, 'read_text', read_text), \
                patch.object(Path, 'read_bytes', return_value=b''), \
                patch('subprocess.run', side_effect=PackagingReached), \
                patch('subprocess.Popen', side_effect=AssertionError('execution forbidden')):
            runpy.run_path(str(RUNNER), run_name='__main__')

    def rejected(self, flags, native=True):
        with self.assertRaises(SystemExit) as caught:
            self.run_cli(flags, native)
        self.assertEqual(caught.exception.code, 2)

    def test_plex_requires_explicit_native_mode(self):
        self.rejected(['--plex-trial'])
        self.rejected(['--execute', '--plex-trial'], native=False)
        for mode in ['--navigation-only', '--interactive', '--status-only']:
            self.rejected(['--execute', '--plex-trial', mode])
        self.rejected(['--execute', '--plex-trial', '--bundle', '/unused'])
        with self.assertRaises(PackagingReached):
            self.run_cli(['--execute', '--plex-trial'])

    def test_fresh_idle_none_trial_flag_is_removed(self):
        # The stock-bar admission subsumes the former Plex-trial-only experiment.
        self.rejected(['--execute', '--plex-trial', '--plex-trial-fresh-idle-none'])

    def test_requires_execute(self):
        self.rejected(['--navigation-only'])

    def test_excludes_interactive(self):
        self.rejected(['--execute', '--navigation-only', '--interactive'])

    def test_excludes_status(self):
        self.rejected(['--execute', '--navigation-only', '--status-only'])

    def test_excludes_bundle(self):
        self.rejected(['--execute', '--navigation-only', '--bundle', '/unused'])

    def test_requires_native_candidate(self):
        self.rejected(['--execute', '--navigation-only'], native=False)

    def test_admits_explicit_native_navigation_to_packaging_only(self):
        with self.assertRaises(PackagingReached):
            self.run_cli(['--execute', '--navigation-only'])

    def test_native_execution_still_requires_explicit_mode(self):
        self.rejected(['--execute'])

    def test_normal_status_still_admitted(self):
        with self.assertRaises(PackagingReached):
            self.run_cli(['--execute', '--status-only'])

    def test_normal_interactive_still_admitted(self):
        with self.assertRaises(PackagingReached):
            self.run_cli(['--execute', '--interactive'])


if __name__ == '__main__':
    unittest.main()
