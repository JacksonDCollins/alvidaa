import json
import struct
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import probe


def elf(records=None):
    if records is None:
        records = [("format", 1), ("pointer.size", 4), ("Lock4Parameter.sizeof", 32)]
    payload = b"".join(struct.pack("<60sI", key.encode(), value) for key, value in records)
    names = b"\0.shstrtab\0.alvidaa_abi\0"
    header = bytearray(52)
    header[:7] = b"\x7fELF\x01\x01\x01"
    struct.pack_into("<HHI", header, 16, 1, 40, 1)
    struct.pack_into("<I", header, 32, 52)
    struct.pack_into("<HHH", header, 46, 40, 3, 1)
    table = bytes(40)
    table += struct.pack("<10I", 1, 3, 0, 0, 172, len(names), 0, 0, 1, 0)
    table += struct.pack("<10I", 11, 1, 0, 0, 172 + len(names), len(payload), 0, 0, 4, 0)
    return bytes(header) + table + names + payload


class LayoutTests(unittest.TestCase):
    def test_reads_arm_constant_data(self):
        self.assertEqual(probe.layouts(elf())["Lock4Parameter.sizeof"], 32)

    def test_rejects_truncation(self):
        data = elf()
        for length in [0, 16, 51, 60, 171, len(data) - 1]:
            with self.subTest(length=length), self.assertRaises(ValueError):
                probe.layouts(data[:length])

    def test_rejects_wrong_architecture_and_section_metadata(self):
        mutations = [(4, "B", 2), (5, "B", 2), (16, "H", 2), (18, "H", 62),
                     (32, "I", 0xFFFFFFFF), (46, "H", 64), (48, "H", 0),
                     (50, "H", 9), (96, "I", 1), (132, "I", 0xFFFFFFFF),
                     (136, "I", 8), (148, "I", 0xFFFFFFFF)]
        for offset, kind, value in mutations:
            data = bytearray(elf())
            struct.pack_into("<" + kind, data, offset, value)
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                probe.layouts(data)

    def test_rejects_bad_records(self):
        for records in [[], [("format", 1)], [("format", 2), ("pointer.size", 4)],
                        [("format", 1), ("pointer.size", 8)],
                        [("format", 1), ("pointer.size", 4), ("format", 1)],
                        [("format", 1), ("pointer.size", 4), ("", 0)],
                        [("format", 1), ("pointer.size", 4), ("x" * 60, 0)]]:
            with self.subTest(records=records), self.assertRaises(ValueError):
                probe.layouts(elf(records))


class WorkflowTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        (self.root / "firmware").mkdir()
        self.headers = self.root / "headers"
        (self.headers / "include").mkdir(parents=True)
        (self.headers / "lib" / "direct").mkdir(parents=True)
        (self.headers / "include" / "directfb.h").write_text("/* fixture */\n")
        self.output = self.root / "firmware" / "new-run"
        self.repo_patch = patch.object(probe, "REPO", self.root)
        self.repo_patch.start()
        self.addCleanup(self.repo_patch.stop)

    def test_output_stays_private_and_preserves_prior_runs(self):
        self.assertEqual(probe.private_output(self.output), self.output)
        for path in [self.root / "public", self.root / "firmware"]:
            with self.assertRaises(ValueError):
                probe.private_output(path)
        (self.root / "firmware" / "escape").symlink_to(self.root, target_is_directory=True)
        with self.assertRaises(ValueError):
            probe.private_output(self.root / "firmware" / "escape" / "public")

    def test_hashes_track_header_changes(self):
        before = probe.header_hashes(self.headers)
        (self.headers / "include" / "directfb.h").write_text("/* changed */\n")
        self.assertNotEqual(before, probe.header_hashes(self.headers))
        with self.assertRaises(ValueError):
            probe.header_hashes(self.root / "missing")

    def compile_fixture(self, command, check):
        self.assertTrue(check)
        self.assertIn("-c", command)
        self.assertIn("arm-linux-gnueabihf", command)
        self.assertNotIn("-ldirectfb", command)
        Path(command[command.index("-o") + 1]).write_bytes(elf())
        Path(command[command.index("-MJ") + 1]).write_text('{"arguments": ["fixture"]},\n')

    def test_build_only_compiles_and_inspects(self):
        with (
            patch.object(probe.subprocess, "run", side_effect=self.compile_fixture) as run,
            patch.object(probe.subprocess, "check_output",
                         side_effect=["Tag_ABI_VFP_args: VFP registers\n", "test-zig\n"]),
        ):
            result = probe.build(self.headers, self.output)
        self.assertEqual(run.call_count, 1)
        self.assertEqual(result["status"], "candidate-layout-only-not-runtime-ABI-verified")
        self.assertEqual(json.loads((self.output / "report.json").read_text()), result)
        self.assertTrue((self.output / "compile_commands.json").is_file())

    def test_rejects_soft_float_object(self):
        with (
            patch.object(probe.subprocess, "run", side_effect=self.compile_fixture),
            patch.object(probe.subprocess, "check_output", return_value=""),
            self.assertRaisesRegex(ValueError, "hard-float"),
        ):
            probe.build(self.headers, self.output)
        self.assertFalse((self.output / "report.json").exists())

    def test_rejects_headers_changed_during_compile(self):
        def change_headers(command, check):
            self.compile_fixture(command, check)
            (self.headers / "include" / "directfb.h").write_text("changed")
        with (
            patch.object(probe.subprocess, "run", side_effect=change_headers),
            self.assertRaisesRegex(ValueError, "changed during compilation"),
        ):
            probe.build(self.headers, self.output)


if __name__ == "__main__":
    unittest.main()
