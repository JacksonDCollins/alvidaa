import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent


class WindowLifecycleTests(unittest.TestCase):
    def test_lifecycle_and_failure_cleanup_with_fake_interfaces(self):
        compiler = shutil.which("cc")
        if not compiler:
            self.skipTest("A host C compiler is required for the lifecycle test")
        with tempfile.TemporaryDirectory() as directory:
            executable = Path(directory) / "window-probe-test"
            built = subprocess.run(
                [compiler, "-std=c11", "-Wall", "-Wextra", "-Werror",
                 "-I" + str(HERE / "tests" / "include"),
                 str(HERE / "window-probe.c"), str(HERE / "tests" / "window-probe-test.c"),
                 "-o", str(executable)], capture_output=True, text=True, timeout=30,
            )
            self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
            tested = subprocess.run([str(executable)], capture_output=True, text=True, timeout=5)
            self.assertEqual(tested.returncode, 0, tested.stdout + tested.stderr)

    def test_colour_lifecycle_with_sanitizers(self):
        compiler = shutil.which("cc")
        if not compiler:
            self.skipTest("A host C compiler is required")
        for profile, layer1, upload in (("small", False, False), ("large", False, False),
                                       ("large", True, False), ("capture", False, False),
                                       ("capture", True, False), ("small", True, True),
                                       ("capture", True, True)):
            with self.subTest(profile=profile, layer1=layer1, upload=upload), tempfile.TemporaryDirectory() as directory:
                executable = Path(directory) / "colour-probe-test"
                flags = ([] if profile == "small" else [f"-DALVIDAA_COLOUR_{profile.upper()}=1"]) + (
                    ["-DALVIDAA_COLOUR_LAYER1=1"] if layer1 else [])
                if upload:
                    flags.append("-DALVIDAA_COLOUR_UPLOAD=1")
                built = subprocess.run(
                    [compiler, "-std=c11", "-Wall", "-Wextra", "-Werror",
                     "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                     "-DALVIDAA_NATIVE_TEST=1", *flags, str(HERE / "colour-probe.c"),
                     str(HERE / "tests" / "colour-probe-test.c"), "-o", str(executable)],
                    capture_output=True, text=True, timeout=30,
                )
                self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
                tested = subprocess.run([str(executable)], capture_output=True, text=True, timeout=5)
                self.assertEqual(tested.returncode, 0, tested.stdout + tested.stderr)

    def test_native_attachment_failure_paths_with_fake_api(self):
        compiler = shutil.which("cc")
        if not compiler:
            self.skipTest("A host C compiler is required for the native entry test")
        for layer1 in (False, True):
            with self.subTest(layer1=layer1), tempfile.TemporaryDirectory() as directory:
                executable = Path(directory) / "native-entry-test"
                flags = ["-DALVIDAA_COLOUR_LAYER1=1"] if layer1 else []
                built = subprocess.run(
                    [compiler, "-std=c11", "-Wall", "-Wextra", "-Werror",
                     "-DALVIDAA_NATIVE_TEST=1", *flags, str(HERE / "native-entry.c"),
                     str(HERE / "tests" / "native-entry-test.c"), "-o", str(executable)],
                    capture_output=True, text=True, timeout=30,
                )
                self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
                tested = subprocess.run([str(executable)], capture_output=True, text=True, timeout=5)
                self.assertEqual(tested.returncode, 0, tested.stdout + tested.stderr)


if __name__ == "__main__":
    unittest.main()
