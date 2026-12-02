"""Host process tests for the RAM-light monitor; never contacts a TV."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import time
import unittest

SCRIPT = Path(__file__).with_name('fmtv-guard.sh').read_text()

class GuardTests(unittest.TestCase):
    def run_guard(self, lose_parent, expire_lease=False):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            box = root / 'box'
            box.write_text('#!/bin/sh\n[ "$1" = sleep ] || exit 127\nexec "$@"\n')
            box.chmod(0o700)
            restore = root / 'restore.cjs'
            restore.write_text('require("fs").writeFileSync(process.argv[3],process.argv[2]);')
            parent = subprocess.Popen(['sleep', '30'])
            guard = None
            try:
                stat = Path(f'/proc/{parent.pid}/stat').read_text()
                start = stat[stat.rfind(')')+2:].split()[19]
                exe = str(Path(f'/proc/{parent.pid}/exe').resolve())
                ready, result = root / 'ready', root / 'result'
                node = shutil.which('node')
                assert node is not None, 'Node is required for recovery tests'
                lease = root / 'lease'
                lease.write_text(str(int(float(Path('/proc/uptime').read_text().split()[0]))) + '\n')
                guard = subprocess.Popen(['/bin/sh', '-c', SCRIPT, 'test-guard', str(box), str(parent.pid), start, exe,
                                          node, str(restore), str(result), str(ready)] + ([str(lease)] if expire_lease else []), stderr=subprocess.DEVNULL)
                deadline = time.monotonic() + 3
                while not ready.exists() and time.monotonic() < deadline:
                    time.sleep(0.02)
                self.assertEqual(ready.read_text(), 'READY\n')
                if lose_parent or expire_lease:
                    if expire_lease:
                        lease.write_text('0\n')
                    else:
                        parent.terminate()
                        parent.wait(timeout=3)
                    self.assertEqual(guard.wait(timeout=5), 0)
                    self.assertEqual(result.read_text(), '--restore-now')
                else:
                    guard.terminate()
                    self.assertEqual(guard.wait(timeout=3), 0)
                    self.assertFalse(result.exists())
            finally:
                if parent.poll() is None:
                    parent.terminate()
                parent.wait(timeout=3)
                if guard is not None and guard.poll() is None:
                    guard.kill()
                    guard.wait(timeout=3)

    def test_parent_loss_runs_existing_recovery(self):
        self.run_guard(True)

    def test_expired_interactive_lease_runs_recovery(self):
        self.run_guard(False, True)

    def test_normal_cleanup_does_not_restart(self):
        self.run_guard(False)

if __name__ == '__main__':
    unittest.main()
