"""Host transport checkpoint: real fake DSO; never loads/executes a vendor DSO."""
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
CASES = ['adapter-first', 'owner-first', *['fail-' + str(i) for i in range(1, 5)],
         *['invalid-' + str(i) for i in range(5)], 'read-races', 'unsupported',
         'serialization', 'revoke-inflight', 'callback-race', 'final-getter-owner-loss',
         *['admission-' + str(i) for i in range(5)], 'preadmission-shutdown',
         *['attempted-' + str(i) for i in range(1, 5)], 'duplicate-request',
         'reentrancy', 'transaction-serialization', 'model-transport-transaction',
         'optional-hdr-policy']


class NativeSourceRpc(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory(prefix='native-source-rpc-')
        cls.directory = Path(cls.tmp.name)
        cls.library = cls.directory / 'libfake-source.so'
        cls.binary = cls.directory / 'native-source-rpc-tests'
        cls.lifetime_binary = cls.directory / 'native-source-library-lifetime-tests'
        cls.model_binary = cls.directory / 'native-source-model-tests'
        flags = ['-std=c++11', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function',
                 '-pthread', '-I', str(HERE)]
        # Optional host sanitizers; production/ARM build remains parent-only.
        flags += os.environ.get('NATIVE_SOURCE_TEST_FLAGS', '').split()
        subprocess.run(['g++', *flags, '-shared', '-fPIC',
                        str(HERE / 'native_source_fake.cpp'), '-o', str(cls.library)],
                       check=True, capture_output=True, timeout=60)
        subprocess.run(['g++', *flags, str(HERE / 'native_source_rpc_tests.cpp'),
                        '-L', str(cls.directory), '-lfake-source',
                        '-Wl,-rpath,' + str(cls.directory), '-Wl,--wrap=dlopen',
                        '-ldl', '-o', str(cls.binary)],
                       check=True, capture_output=True, timeout=60)
        # No -lfake-source: a DT_NEEDED dependency would mask unloading errors.
        subprocess.run(['g++', *flags,
                        str(HERE / 'native_source_library_lifetime_tests.cpp'),
                        '-Wl,--wrap=dlopen', '-ldl', '-o', str(cls.lifetime_binary)],
                       check=True, capture_output=True, timeout=60)

        subprocess.run(['g++', *flags, str(HERE / 'native_source_tests.cpp'),
                        '-ldl', '-o', str(cls.model_binary)],
                       check=True, capture_output=True, timeout=60)

    def test_model_and_supervisor_contracts(self):
        result = subprocess.run([str(self.model_binary)], check=True,
                                capture_output=True, text=True, timeout=15)
        self.assertIn('12 test groups passed (synthetic stock-bar lifecycle)', result.stdout)

    def test_library_lifetime_without_dt_needed(self):
        dynamic = subprocess.run(['readelf', '-d', str(self.lifetime_binary)],
                                 check=True, capture_output=True, text=True, timeout=15)
        self.assertIn('(NEEDED)', dynamic.stdout)
        self.assertNotIn(self.library.name, dynamic.stdout)
        subprocess.run([str(self.lifetime_binary), str(self.library)],
                       check=True, capture_output=True, timeout=15)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()


def transport_case(case):
    def test(self):
        subprocess.run([str(self.binary), str(self.library), case],
                       check=True, capture_output=True, timeout=15)
    return test


for case in CASES:
    setattr(NativeSourceRpc, 'test_' + case.replace('-', '_'), transport_case(case))


if __name__ == '__main__':
    unittest.main()
