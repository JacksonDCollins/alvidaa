#!/usr/bin/env python3
"""Host executable tests; fixtures are never executed as vendor/ARM binaries."""
import hashlib
import os
import resource
import signal
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import check_cxx_abi as abi
from check_cxx_abi import TV_LIBRARY, TV_SHA256, check_abi

HERE = Path(__file__).resolve().parent
GNU_ABI = Path(os.environ['TASK150_GNU_ABI']) if os.environ.get('TASK150_GNU_ABI') else None


def run(*args):
    return subprocess.run(list(map(str, args)), check=True, capture_output=True, text=True)


@unittest.skipUnless(TV_LIBRARY.exists(), 'pinned TV libstdc++.so.6 not present (set ALVIDAA_TV_LIBSTDCXX)')
class CxxAbiGuardTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='task150-guard-')
        self.addCleanup(self.temp.cleanup)
        self.directory = Path(self.temp.name)

    def candidate(self, symbol, version, weak=False):
        provider = self.directory / 'provider.c'
        provider.write_text(f'void {symbol}(void) {{}}\n')
        versions = self.directory / 'versions.map'
        versions.write_text(f'{version} {{ global: {symbol}; local: *; }};\n')
        run('cc', '-shared', '-fPIC', provider, '-Wl,-soname,libstdc++.so.6',
            '-Wl,--version-script=' + str(versions), '-o', self.directory / 'libstdc++.so.6')
        source = self.directory / 'candidate.c'
        attribute = '__attribute__((weak))' if weak else ''
        source.write_text(f'extern void {symbol}(void) {attribute};\nvoid probe(void) {{ {symbol}(); }}\n')
        candidate = self.directory / 'candidate.so'
        run('cc', '-shared', '-fPIC', source, '-Wl,--no-as-needed',
            '-L' + str(self.directory), '-l:libstdc++.so.6', '-o', candidate)
        return candidate

    def test_candidate_replacement_during_inspection(self):
        candidate = self.candidate('__cxa_begin_catch', 'CXXABI_1.3')
        digest = hashlib.sha256(candidate.read_bytes()).hexdigest()
        inspect = abi.inspect
        def replacing(path, option):
            if option == '--version-info':
                candidate.write_bytes(b'replaced during inspection')
            return inspect(path, option)
        with patch.object(abi, 'inspect', side_effect=replacing):
            result = check_abi(candidate)
        self.assertEqual(result['candidateSha256'], digest)

    def test_runtime_replacement_after_pinning(self):
        candidate = self.candidate('__cxa_begin_catch', 'CXXABI_1.3')
        library = self.directory / 'pinned-runtime.so'
        library.write_bytes(TV_LIBRARY.read_bytes())
        inspect = abi.inspect
        def replacing(path, option):
            library.write_bytes(b'replaced after pinning')
            return inspect(path, option)
        with patch.object(abi, 'inspect', side_effect=replacing):
            result = check_abi(candidate, library=library)
        self.assertEqual(result['librarySha256'], TV_SHA256)

    def test_checker_rejects_unparsed_payload_race(self):
        candidate = self.candidate('__cxa_begin_catch', 'CXXABI_1.3')
        read_bytes = Path.read_bytes
        # Model A/B/A: read_bytes returns A, pathname readelf would see B.
        # The checker must instead parse a private snapshot of A.
        def changing(path):
            if path == candidate:
                return b'not ELF: unparsed payload'
            return read_bytes(path)
        with (
            patch.object(Path, 'read_bytes', changing),
            self.assertRaises(subprocess.CalledProcessError),
        ):
            check_abi(candidate)

    def test_pinned_library_identity(self):
        self.assertEqual(hashlib.sha256(TV_LIBRARY.read_bytes()).hexdigest(), TV_SHA256)

    def test_compatible_symbol_and_version(self):
        candidate = self.candidate('__cxa_begin_catch', 'CXXABI_1.3')
        result = check_abi(candidate)
        self.assertIn('__cxa_begin_catch@CXXABI_1.3', result['requiredSymbols'])
        self.assertEqual(result['librarySha256'], TV_SHA256)
        self.assertEqual(run('python3', HERE / 'check_cxx_abi.py', candidate).returncode, 0)

    def test_compatible_glibcxx_symbol(self):
        result = check_abi(self.candidate('_ZSt9terminatev', 'GLIBCXX_3.4'))
        self.assertIn('_ZSt9terminatev@GLIBCXX_3.4', result['requiredSymbols'])

    def test_missing_glibcxx_symbol_rejected(self):
        with self.assertRaisesRegex(ValueError, '_Ztask150_missing@GLIBCXX_3.4'):
            check_abi(self.candidate('_Ztask150_missing', 'GLIBCXX_3.4'))

    def test_new_terminate_requirement_rejected(self):
        candidate = self.candidate('__cxa_call_terminate', 'CXXABI_1.3.15')
        with self.assertRaisesRegex(ValueError, '__cxa_call_terminate@CXXABI_1.3.15'):
            check_abi(candidate)
        result = subprocess.run(['python3', str(HERE / 'check_cxx_abi.py'), str(candidate)], check=False, capture_output=True, text=True)
        self.assertEqual(result.returncode, 1)
        self.assertIn('Unsatisfied', result.stderr)

    def test_arbitrary_missing_symbol_rejected_at_existing_version(self):
        with self.assertRaisesRegex(ValueError, '__task150_missing@CXXABI_1.3'):
            check_abi(self.candidate('__task150_missing', 'CXXABI_1.3'))

    def test_wrong_version_of_existing_symbol_rejected(self):
        with self.assertRaisesRegex(ValueError, '__cxa_begin_catch@CXXABI_1.3.1'):
            check_abi(self.candidate('__cxa_begin_catch', 'CXXABI_1.3.1'))

    def test_weak_requirements_checked(self):
        with self.assertRaisesRegex(ValueError, '__task150_missing@CXXABI_1.3'):
            check_abi(self.candidate('__task150_missing', 'CXXABI_1.3', weak=True))

    def test_other_version_namespace_owned_by_libstdcxx_checked(self):
        with self.assertRaisesRegex(ValueError, '__task150_missing@OTHER_1'):
            check_abi(self.candidate('__task150_missing', 'OTHER_1'))

    def test_hash_mismatch_rejected(self):
        candidate = self.candidate('__cxa_begin_catch', 'CXXABI_1.3')
        with self.assertRaisesRegex(ValueError, 'hash mismatch'):
            check_abi(candidate, library=self.directory / 'libstdc++.so.6')

    def test_custom_tv_libstdcxx_unpinned_and_cli(self):
        candidate = self.candidate('__cxa_begin_catch', 'CXXABI_1.3')
        custom_lib = self.directory / 'custom_libstdc++.so.6'
        custom_lib.write_bytes(TV_LIBRARY.read_bytes() + b'\x00')
        receipt = check_abi(candidate, library=custom_lib, expected_sha256=None)
        self.assertEqual(receipt['status'], 'compatible')
        self.assertNotEqual(receipt['librarySha256'], TV_SHA256)
        cli = subprocess.run(
            ['python3', str(HERE / 'check_cxx_abi.py'), str(candidate), '--tv-libstdcxx', str(custom_lib)],
            check=False, capture_output=True, text=True,
        )
        self.assertEqual(cli.returncode, 0, cli.stderr)
        cli_bad_pin = subprocess.run(
            ['python3', str(HERE / 'check_cxx_abi.py'), str(candidate),
             '--tv-libstdcxx', str(custom_lib), '--tv-libstdcxx-sha256', TV_SHA256],
            check=False, capture_output=True, text=True,
        )
        self.assertNotEqual(cli_bad_pin.returncode, 0)
        self.assertIn('hash mismatch', cli_bad_pin.stderr)

    def test_non_elf_rejected(self):
        candidate = self.directory / 'invalid'
        candidate.write_text('not ELF')
        with self.assertRaises(subprocess.CalledProcessError):
            check_abi(candidate)

    def test_unversioned_unknown_cxx_import_rejected(self):
        source = self.directory / 'unversioned.c'
        source.write_text('extern void __cxa_unknown_task150(void); void probe(void) { __cxa_unknown_task150(); }')
        candidate = self.directory / 'unversioned.so'
        run('cc', '-shared', '-fPIC', source, '-o', candidate)
        with self.assertRaisesRegex(ValueError, '__cxa_unknown_task150'):
            check_abi(candidate)


class CxxAbiCeilingTests(unittest.TestCase):
    """Runs unconditionally (no local TV libstdc++.so.6 dump required)."""

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='task150-ceiling-')
        self.addCleanup(self.temp.cleanup)
        self.directory = Path(self.temp.name)

    def candidate(self, symbol, version):
        provider = self.directory / 'provider.c'
        provider.write_text(f'void {symbol}(void) {{}}\n')
        versions = self.directory / 'versions.map'
        versions.write_text(f'{version} {{ global: {symbol}; local: *; }};\n')
        run('cc', '-shared', '-fPIC', provider, '-Wl,-soname,libstdc++.so.6',
            '-Wl,--version-script=' + str(versions), '-o', self.directory / 'libstdc++.so.6')
        source = self.directory / 'candidate.c'
        source.write_text(f'extern void {symbol}(void);\nvoid probe(void) {{ {symbol}(); }}\n')
        candidate = self.directory / 'candidate.so'
        run('cc', '-shared', '-fPIC', source, '-Wl,--no-as-needed',
            '-L' + str(self.directory), '-l:libstdc++.so.6', '-o', candidate)
        return candidate

    def test_accepts_up_to_gcc6_ceiling_and_cli_flag(self):
        for sym, ver in (
            ('__cxa_begin_catch', 'CXXABI_1.3'),
            ('__cxa_thread_atexit', 'CXXABI_1.3.9'),
            ('_ZSt9terminatev', 'GLIBCXX_3.4.22'),
        ):
            with self.subTest(sym=sym, ver=ver):
                cand = self.candidate(sym, ver)
                receipt = abi.check_abi_ceiling(cand)
                self.assertEqual(receipt['status'], 'compatible')
                self.assertEqual(receipt['mode'], 'version-ceiling')
                self.assertIn(f'{sym}@{ver}', receipt['requiredSymbols'])
        cli = subprocess.run(
            ['python3', str(HERE / 'check_cxx_abi.py'), str(self.candidate('__cxa_begin_catch', 'CXXABI_1.3')),
             '--ceiling-only'],
            check=False, capture_output=True, text=True,
        )
        self.assertEqual(cli.returncode, 0, cli.stderr)

    def test_rejects_above_ceiling_or_unknown_version_namespace(self):
        for sym, ver in (
            ('__cxa_call_terminate', 'CXXABI_1.3.15'),
            ('_ZSt_new_sym', 'GLIBCXX_3.4.23'),
            ('__task150_other', 'OTHER_1'),
        ):
            with self.subTest(sym=sym, ver=ver), self.assertRaisesRegex(ValueError, ver):
                abi.check_abi_ceiling(self.candidate(sym, ver))

    def test_cli_falls_back_to_ceiling_when_default_dump_absent(self):
        cand = self.candidate('__cxa_begin_catch', 'CXXABI_1.3')
        env = dict(os.environ, ALVIDAA_TV_LIBSTDCXX=str(self.directory / 'missing-libstdc++.so.6'))
        cli = subprocess.run(
            ['python3', str(HERE / 'check_cxx_abi.py'), str(cand)],
            check=False, capture_output=True, text=True, env=env,
        )
        self.assertEqual(cli.returncode, 0, cli.stderr)
        self.assertIn('"mode": "version-ceiling"', cli.stdout)


@unittest.skipUnless(GNU_ABI is not None and (GNU_ABI / 'unwind-cxx.h').exists(), 'GCC libsupc++ headers not configured (set TASK150_GNU_ABI)')
class CxaCallTerminateTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        assert GNU_ABI is not None
        cls.temp = tempfile.TemporaryDirectory(prefix='task150-semantics-')
        cls.binary = Path(cls.temp.name) / 'semantics'
        run('g++', '-std=c++11', '-O2', '-Wall', '-Wextra', '-Werror',
            '-I' + str(GNU_ABI), HERE / 'cxa_call_terminate.cpp',
            HERE / 'cxa_call_terminate_tests.cpp',
            '-Wl,--version-script=' + str(HERE / 'local.map'), '-o', cls.binary)

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def scenario(self, name, expected):
        def no_core():
            resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
        child = subprocess.run([str(self.binary), name], check=False, capture_output=True, timeout=5, preexec_fn=no_core)
        self.assertEqual(child.returncode, expected, child.stderr)

    def test_native_preserves_saved_handler_and_active_exception(self):
        self.scenario('native', 42)

    def test_dependent_preserves_saved_handler_and_active_exception(self):
        self.scenario('dependent', 42)

    def test_null_uses_current_handler(self):
        self.scenario('null', 43)

    def test_foreign_uses_current_handler(self):
        self.scenario('foreign', 44)

    def test_returning_handler_aborts(self):
        self.scenario('returns', -signal.SIGABRT)

    def test_throwing_handler_aborts(self):
        self.scenario('throws', -signal.SIGABRT)

    def test_compiler_generated_noexcept_boundary_terminates(self):
        self.scenario('noexcept', 42)

    def test_compiler_generated_double_exception_cleanup_terminates(self):
        self.scenario('cleanup', 42)

    def test_ordinary_exception_still_catchable(self):
        self.scenario('ordinary', 0)

    def test_helper_is_local_not_a_second_dynamic_runtime(self):
        dynamic = run('readelf', '-W', '--dyn-syms', self.binary).stdout
        self.assertNotIn('__cxa_call_terminate', dynamic)
        symbols = run('readelf', '-W', '--syms', self.binary).stdout
        self.assertRegex(symbols, r'LOCAL\s+DEFAULT\s+\d+\s+__cxa_call_terminate')


if __name__ == '__main__':
    unittest.main(verbosity=2)
