"""Actual software-EGL shader/readback and failure cleanup; never a TV connection."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent


class EglFboTests(unittest.TestCase):
    def test_shader_readback_cancellation_and_faults(self):
        compiler = shutil.which("cc")
        pkg = shutil.which("pkg-config")
        if not compiler or not pkg:
            self.skipTest("Host C compiler and pkg-config required")
        flags = subprocess.run([pkg, "--cflags", "--libs", "egl", "glesv2"],
                               capture_output=True, text=True, timeout=10)
        if flags.returncode:
            self.skipTest("Host EGL/GLES development packages required")
        with tempfile.TemporaryDirectory() as directory:
            executable = Path(directory) / "egl-fbo-test"
            command = [compiler, "-std=c11", "-Wall", "-Wextra", "-Werror",
                       "-DALVIDAA_NATIVE_TEST=1", "-DALVIDAA_FBO_HOST_TEST=1",
                       str(HERE / "egl-fbo.c"), str(HERE / "tests/egl-fbo-test.c"),
                       "-ldl", *flags.stdout.split(), "-o", str(executable)]
            built = subprocess.run(command, capture_output=True, text=True, timeout=30)
            self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
            env = {**os.environ, "LIBGL_ALWAYS_SOFTWARE": "1"}
            tested = subprocess.run([str(executable)], capture_output=True, text=True,
                                    env=env, timeout=60)
            self.assertEqual(tested.returncode, 0, tested.stdout + tested.stderr)


if __name__ == "__main__":
    unittest.main()
