#!/usr/bin/env python3
"""Host-only tests of actual settings RPC marshalling and renderer release barrier."""
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent


class NativeSettingsAdapterTests(unittest.TestCase):
    def run_command(self, args):
        subprocess.run([str(arg) for arg in args], check=True, timeout=60)

    def test_rpc_arguments_observation_policy_and_async_adapter(self):
        with tempfile.TemporaryDirectory(prefix='.settings-rpc-', dir=ROOT) as output:
            binary = Path(output) / 'adapter'
            self.run_command(['g++', '-std=c++11', '-pthread', '-Wall', '-Wextra',
                              '-Werror', '-Wno-unused-function',
                              ROOT / 'settings_tests/adapter_rpc.cpp', '-ldl', '-o', binary])
            self.run_command([binary])

    def test_pre_teardown_retention_forced_loss_and_legacy_window(self):
        with tempfile.TemporaryDirectory(prefix='.settings-barrier-', dir=ROOT) as output:
            for name, source in [('barrier', 'settings_tests/release_barrier.c'),
                                 ('legacy-window', 'test_window.c')]:
                binary = Path(output) / name
                self.run_command(['gcc', '-std=c11', '-D_GNU_SOURCE', '-Wall', '-Wextra',
                                  '-Werror', '-I', ROOT / 'emulator/include', ROOT / source,
                                  ROOT / 'window.c', ROOT / 'model.c', ROOT / 'draw.c',
                                  '-o', binary])
                self.run_command([binary])


if __name__ == '__main__':
    unittest.main()
