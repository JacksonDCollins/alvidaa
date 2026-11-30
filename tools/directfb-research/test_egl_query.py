"""No-display EGL query logic, using only test-owned fake interfaces."""
import pathlib
import shutil
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent


class EglQueryTests(unittest.TestCase):
    def test_bounded_query_and_cancellation(self):
        self.compile_and_run("egl-query")

    def test_display_lifecycle_and_failed_teardown(self):
        self.compile_and_run("egl-display")

    def compile_and_run(self, name):
        compiler = shutil.which("cc")
        if not compiler:
            self.skipTest("Host C compiler required")
        with tempfile.TemporaryDirectory() as directory:
            executable = pathlib.Path(directory) / (name + "-test")
            built = subprocess.run(
                [compiler, "-std=c11", "-Wall", "-Wextra", "-Werror",
                 "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                 "-DALVIDAA_NATIVE_TEST=1", str(HERE / (name + ".c")),
                 str(HERE / "tests" / (name + "-test.c")), "-o", str(executable)],
                capture_output=True, text=True, timeout=30,
            )
            self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
            result = subprocess.run([str(executable)], capture_output=True, text=True, timeout=5)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
