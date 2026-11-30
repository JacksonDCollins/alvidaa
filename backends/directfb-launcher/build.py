#!/usr/bin/env python3
"""Build the gated ARM prototype; never upload or execute it on a TV."""

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOURCE = Path(__file__).resolve().parent


def build(output, headers):
    output, headers = Path(output).resolve(), Path(headers).resolve()
    if not output.is_relative_to(ROOT / 'firmware') or output.exists():
        raise ValueError('Use a fresh private firmware/ output directory')
    if not (headers / 'include/directfb.h').is_file():
        raise ValueError('Original vendor DirectFB headers required')
    if shutil.disk_usage(ROOT).free < 8 * 1024**3:
        raise ValueError('Host disk reserve would be violated')
    memory = dict(line.split(':', 1) for line in Path('/proc/meminfo').read_text().splitlines())
    if int(memory['MemAvailable'].split()[0]) * 1024 < 4 * 1024**3:
        raise ValueError('Host available-memory reserve would be violated')
    sources = [SOURCE / name for name in ['main.c', 'model.c', 'draw.c', 'window.c', 'process_gate.c']]
    sources.append(SOURCE / 'loader_gate.c')
    helper_source = SOURCE / 'loader_exec.c'
    inputs = sources + list(SOURCE.glob('*.h')) + [SOURCE / 'loader_gate.h', helper_source]
    inputs += sorted((headers / 'include').rglob('*.h')) + sorted((headers / 'lib/direct').rglob('*.h'))
    def digest(p):
        return hashlib.sha256(p.read_bytes()).hexdigest()

    before = {str(p): digest(p) for p in inputs}
    output.mkdir(parents=True)
    binary = output / 'alvidaa-directfb-launcher'
    command = ['zig', 'cc', '-target', 'arm-linux-gnueabihf.2.31', '-mfloat-abi=hard', '-mfpu=neon', '-std=c11', '-O2',
               '-Wall', '-Wextra', '-Werror', '-I' + str(headers / 'include'),
               '-I' + str(headers / 'lib'), *map(str, sources), '-ldl',
               '-Wl,-z,relro', '-Wl,-z,now', '-o', str(binary)]
    helper = output / 'loader-exec'
    helper_command = command[:command.index('-I' + str(headers / 'include'))] + [str(helper_source), '-o', str(helper)]
    with (output / 'build.log').open('x') as log:
        subprocess.run(command, stdout=log, stderr=subprocess.STDOUT, check=True)
        subprocess.run(helper_command, stdout=log, stderr=subprocess.STDOUT, check=True)
    if before != {str(p): digest(p) for p in inputs}:
        raise ValueError('Build input changed')
    def inspect(*args):
        return subprocess.check_output(['readelf', *args, str(binary)], text=True,
                                       env={**os.environ, 'LC_ALL': 'C'})
    elf, dynamic, attributes, symbols = inspect('-h'), inspect('-d'), inspect('-A'), inspect('-Ws')
    versions = sorted(set(re.findall(r'GLIBC_([0-9]+\.[0-9]+)', inspect('--version-info'))),
                      key=lambda v: tuple(map(int, v.split('.'))))
    assert 'ELF32' in elf and re.search(r'Machine:\s+ARM\b', elf)
    # Zig/lld can omit the optional VFP attribute on this integer-only program.
    # Require the authoritative ELF hard-float flag; reject contradictory tags.
    raw = binary.read_bytes()
    assert raw[:7] == b'\x7fELF\x01\x01\x01'
    flags = int.from_bytes(raw[36:40], 'little')
    assert flags >> 24 == 5 and flags & 0x400 and not flags & 0x200
    if 'Tag_ABI_VFP_args:' in attributes:
        assert 'Tag_ABI_VFP_args: VFP registers' in attributes
    assert 'PREINIT_ARRAY' in dynamic and 'RPATH' not in dynamic and 'RUNPATH' not in dynamic
    assert 'alvidaa_loader_prepare_client' in symbols and 'alvidaa_loader_enter_main' in symbols
    assert versions and tuple(map(int, versions[-1].split('.'))) <= (2, 31)
    needed = re.findall(r'Shared library: \[([^]]+)\]', dynamic)
    assert set(needed) <= {'libc.so.6', 'libdl.so.2', 'libpthread.so.0', 'librt.so.1'}
    helper_data = helper.read_bytes()
    assert helper_data[:7] == b'\x7fELF\x01\x01\x01' and int.from_bytes(helper_data[18:20], 'little') == 40
    helper_flags = int.from_bytes(helper_data[36:40], 'little')
    assert helper_flags >> 24 == 5 and helper_flags & 0x400 and not helper_flags & 0x200
    helper_versions = re.findall(r'GLIBC_([0-9]+\.[0-9]+)', subprocess.check_output(['readelf', '--version-info', str(helper)], text=True))
    assert helper_versions and all(tuple(map(int, v.split('.'))) <= (2, 31) for v in helper_versions)
    report = {'status': 'cross-built-not-TV-tested', 'sha256': digest(binary), 'bytes': binary.stat().st_size,
              'maxGLIBC': versions[-1], 'needed': needed, 'command': command, 'inputs': before,
              'elfFlags': flags, 'armAttributes': attributes,
              'launcher': {'sha256': digest(helper), 'bytes': helper.stat().st_size, 'command': helper_command}}
    (output / 'manifest.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: report[k] for k in ['status', 'sha256', 'bytes', 'maxGLIBC', 'needed']}))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', required=True)
    parser.add_argument('--headers', default=ROOT / 'firmware/55a7kau-09.09o/linux-gui-recon/vendor-source')
    args = parser.parse_args()
    build(args.output, args.headers)
