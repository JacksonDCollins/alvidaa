#!/usr/bin/env python3
"""Compile and inspect candidate header layouts. Never link or run TV code."""
import argparse
import hashlib
import json
import os
import struct
import subprocess
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
SOURCE = Path(__file__).with_name("abi-layout.c")


def private_output(path):
    path = Path(path).resolve()
    if not path.is_relative_to((REPO / "firmware").resolve()):
        raise ValueError("Compiler outputs must remain under gitignored firmware/")
    if path.exists():
        raise ValueError("Use a new output directory to preserve earlier evidence")
    return path


def layouts(data):
    """Read our fixed-size records from an ELF32 little-endian ARM object."""
    def span(offset, size):
        if offset < 0 or size < 0 or offset + size > len(data):
            raise ValueError("Truncated ELF range")
        return data[offset:offset + size]

    header = span(0, 52)
    if header[:7] != b"\x7fELF\x01\x01\x01":
        raise ValueError("Expected ELF32 little-endian version 1")
    if struct.unpack_from("<HHI", header, 16) != (1, 40, 1):
        raise ValueError("Expected relocatable ARM object, not an executable")
    offset = struct.unpack_from("<I", header, 32)[0]
    entry_size, count, names_index = struct.unpack_from("<HHH", header, 46)
    if entry_size != 40 or not count or not 0 < names_index < count:
        raise ValueError("Unsupported ELF section table")
    sections = [struct.unpack("<10I", span(offset + i * 40, 40))
                for i in range(count)]
    names = sections[names_index]
    if names[1] != 3:
        raise ValueError("Invalid section-name string table")
    strings = span(names[4], names[5])
    matches = []
    for section in sections:
        start = section[0]
        if start >= len(strings) or b"\0" not in strings[start:]:
            raise ValueError("Invalid section name")
        if strings[start:].split(b"\0", 1)[0] == b".alvidaa_abi":
            if section[1] != 1:  # SHT_PROGBITS: actual constant data, not BSS.
                raise ValueError("Invalid layout section type")
            matches.append(span(section[4], section[5]))
    if len(matches) != 1 or not matches[0] or len(matches[0]) % 64:
        raise ValueError("Missing, duplicate or malformed layout section")
    result = {}
    for name, value in struct.iter_unpack("<60sI", matches[0]):
        if b"\0" not in name:
            raise ValueError("Unterminated layout name")
        name = name.split(b"\0", 1)[0].decode("ascii")
        if not name or name in result:
            raise ValueError("Empty or duplicate layout name")
        result[name] = value
    if result.get("format") != 1 or result.get("pointer.size") != 4:
        raise ValueError("Unsupported layout format or pointer size")
    return result


def header_hashes(root):
    paths = sorted(set((root / "include").rglob("*.h")) |
                   set((root / "lib" / "direct").rglob("*.h")))
    if not (root / "include" / "directfb.h").is_file() or not paths:
        raise ValueError("Expected original vendor include/ and lib/direct/ tree")
    return {str(path.relative_to(root)): hashlib.sha256(path.read_bytes()).hexdigest()
            for path in paths}


def build(headers, output):
    headers = Path(headers).resolve()
    output = private_output(output)
    hashes = header_hashes(headers)
    output.mkdir(parents=True)
    obj = output / "abi-layout.o"
    command = ["zig", "cc", "-target", "arm-linux-gnueabihf", "-std=c11",
               "-Wall", "-Wextra", "-Werror", "-I" + str(headers / "include"),
               "-I" + str(headers / "lib"), "-c", str(SOURCE), "-o", str(obj),
               "-MJ", str(output / "compile-fragment.json")]
    subprocess.run(command, check=True)
    if header_hashes(headers) != hashes:
        raise ValueError("Headers changed during compilation; discard this run")
    attributes = subprocess.check_output(["readelf", "-A", str(obj)], text=True,
                                         env={**os.environ, "LC_ALL": "C"})
    if "Tag_ABI_VFP_args: VFP registers" not in attributes:
        raise ValueError("Object does not advertise the hard-float calling convention")
    report = {
        "status": "candidate-layout-only-not-runtime-ABI-verified",
        "target": "arm-linux-gnueabihf",
        "compiler": subprocess.check_output(["zig", "version"], text=True).strip(),
        "probe_sha256": hashlib.sha256(SOURCE.read_bytes()).hexdigest(),
        "headers_sha256": hashes,
        "object_sha256": hashlib.sha256(obj.read_bytes()).hexdigest(),
        "layouts": layouts(obj.read_bytes()),
        "arm_attributes": attributes,
    }
    (output / "report.json").write_text(json.dumps(report, indent=2) + "\n")
    # Keep an opt-in editor database with the real target and private header paths.
    try:
        fragment = json.loads((output / "compile-fragment.json").read_text().strip().rstrip(","))
    except json.JSONDecodeError as error:
        raise ValueError("Compiler emitted an invalid compilation database") from error
    (output / "compile_commands.json").write_text(json.dumps([fragment], indent=2) + "\n")
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--headers", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        report = build(args.headers, args.output)
    except (ValueError, OSError, subprocess.CalledProcessError) as error:
        parser.exit(1, str(error) + "\n")
    print(json.dumps({"status": report["status"], "layouts": report["layouts"]}, indent=2))


if __name__ == "__main__":
    main()
