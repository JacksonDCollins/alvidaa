# SPDX-License-Identifier: MIT
"""Host-only unit tests for build-fmtv.py and setup-arm-runtime.py."""
import json
import runpy
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

HERE = Path(__file__).resolve().parent
BUILD_MOD = runpy.run_path(str(HERE / 'build-fmtv.py'))
SETUP_MOD = runpy.run_path(str(HERE / 'setup-arm-runtime.py'))


class BuildFmtvTests(unittest.TestCase):
    def test_resolve_runtime_bootlin_self_contained(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'runtime.json').write_text(json.dumps({
                'layout': 'bootlin-self-contained',
                'triple': 'arm-buildroot-linux-gnueabihf',
                'toolchainDir': 'toolchain',
                'sysrootDir': 'toolchain/arm-buildroot-linux-gnueabihf/sysroot',
                'depsDir': 'deps',
                'harfbuzzDir': 'sources/harfbuzz',
            }))
            vendor = root / 'vendor'
            egl = root / 'vendor-egl/include'
            with patch('subprocess.check_output', return_value='8.4.0\n'):
                rt = BUILD_MOD['resolve_runtime'](root, vendor, egl)
            self.assertEqual(rt['layout'], 'bootlin-self-contained')
            self.assertFalse(rt['use_cxa_shim'])
            self.assertIsNone(rt['gnu_abi'])
            self.assertEqual(rt['cxx'], [])
            self.assertEqual(rt['bin'], root / 'toolchain/bin')
            self.assertEqual(rt['archives'], [
                str(root / 'deps/lib/libfreetype.a'),
                str(root / 'deps/lib/libz.a'),
            ])
            self.assertIn('-I' + str(egl), rt['common'])
            self.assertIn('-I' + str(root / 'deps/include'), rt['common'])
            self.assertIn('-I' + str(root / 'deps/include/freetype2'), rt['common'])

    def test_resolve_runtime_legacy_gcc15(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            rt = BUILD_MOD['resolve_runtime'](root, root / 'vendor', None)
            self.assertEqual(rt['layout'], 'legacy-gcc15')
            self.assertTrue(rt['use_cxa_shim'])
            self.assertIn('-nostdinc++', rt['cxx'])
            self.assertEqual(rt['bin'], root / 'bootlin/armv7-eabihf--glibc--stable-2026.08-1/bin')
            self.assertEqual(len(rt['archives']), 6)
            self.assertEqual(rt['gnu_abi'], root / 'sources/gcc-15.3.0/libstdc++-v3/libsupc++')

    def test_resolve_runtime_rejects_unknown_layout(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'runtime.json').write_text(json.dumps({'layout': 'mystery'}))
            with self.assertRaisesRegex(SystemExit, 'mystery'):
                BUILD_MOD['resolve_runtime'](root, root / 'vendor', None)

    def test_check_glibc_versions_accepts_up_to_2_30(self):
        sample = '  0x0010: Name: GLIBC_2.4\n  0x0020: Name: GLIBC_2.29\n  0x0030: Name: GLIBC_2.30\n'
        with patch('subprocess.check_output', return_value=sample):
            versions = BUILD_MOD['check_glibc_versions'](Path('/unused/bin'))
        self.assertEqual(versions, ['GLIBC_2.4', 'GLIBC_2.29', 'GLIBC_2.30'])

    def test_check_glibc_versions_rejects_newer_or_private_or_empty(self):
        for bad in (
            '  Name: GLIBC_2.31\n',
            '  Name: GLIBC_2.30.1\n',
            '  Name: GLIBC_PRIVATE\n',
            '  Name: GLIBCXX_3.4\n',
        ):
            with self.subTest(bad=bad), patch('subprocess.check_output', return_value=bad):
                with self.assertRaises(SystemExit):
                    BUILD_MOD['check_glibc_versions'](Path('/unused/bin'))

    def test_rejects_tv_libstdcxx_sha256_without_library(self):
        with self.assertRaisesRegex(SystemExit, '--tv-libstdcxx-sha256 requires --tv-libstdcxx'):
            BUILD_MOD['main'](['--supervisor', '--arm-runtime', '/tmp/unused', '--tv-libstdcxx-sha256', '0' * 64])


class SetupArmRuntimeTests(unittest.TestCase):
    def test_idempotent_when_runtime_json_exists(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            (out / 'runtime.json').write_text('{"layout": "bootlin-self-contained"}\n')
            with patch('urllib.request.urlopen', side_effect=AssertionError('network forbidden')):
                rc = SETUP_MOD['main'](['--output', str(out)])
            self.assertEqual(rc, 0)

    def test_rejects_invalid_jobs(self):
        with self.assertRaises(SystemExit):
            SETUP_MOD['main'](['--jobs', '0'])


if __name__ == '__main__':
    unittest.main()
