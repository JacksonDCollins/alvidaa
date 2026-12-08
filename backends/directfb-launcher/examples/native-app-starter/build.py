#!/usr/bin/env python3
"""Build and package the minimal Lane 4 native ARMv7 starter app.

Uses the Bootlin ARMv7 toolchain prepared by tv-runner/setup-arm-runtime.py
(default: firmware/arm-runtime) and verifies GLIBC <= 2.30 compatibility
against the TV runtime. Pass --cc cc for a quick host compile check.
"""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tarfile

HERE = Path(__file__).resolve().parent
LAUNCHER_DIR = HERE.parents[1]
ROOT = LAUNCHER_DIR.parents[1]
DFB_INCLUDE = LAUNCHER_DIR / 'dfb_abi' / 'include'


def resolve_arm_cc(arm_runtime: Path) -> tuple[list[str], Path | None]:
    runtime_json = arm_runtime / 'runtime.json'
    if runtime_json.is_file():
        meta = json.loads(runtime_json.read_text(encoding='utf-8'))
        triple = meta.get('triple', 'arm-buildroot-linux-gnueabihf')
        toolchain = arm_runtime / meta.get('toolchainDir', 'toolchain')
        sysroot = arm_runtime / meta.get('sysrootDir', f'toolchain/{triple}/sysroot')
        cc = toolchain / 'bin' / f'{triple}-gcc'
        if not cc.is_file():
            raise SystemExit(f'ARMv7 compiler not found at {cc}')
        return [str(cc), f'--sysroot={sysroot}'], sysroot
    raise SystemExit(
        f'Bootlin runtime not found at {runtime_json}. '
        'Run: python3 backends/directfb-launcher/tv-runner/setup-arm-runtime.py '
        '--output firmware/arm-runtime'
    )


def check_glibc_versions(binary: Path, max_version: tuple[int, ...] = (2, 30)) -> list[str]:
    output = subprocess.check_output(
        ['readelf', '-W', '--version-info', str(binary)],
        text=True,
        env={**os.environ, 'LC_ALL': 'C'},
        stderr=subprocess.PIPE,
    )
    found: set[str] = set()
    bad: list[str] = []
    for token in re.findall(r'\bGLIBC_[A-Za-z0-9_.]+\b', output):
        found.add(token)
        suffix = token[len('GLIBC_'):]
        if not re.fullmatch(r'\d+(?:\.\d+)*', suffix):
            bad.append(token)
            continue
        if tuple(int(p) for p in suffix.split('.')) > max_version:
            bad.append(token)
    if bad:
        max_label = '.'.join(str(p) for p in max_version)
        raise SystemExit(f'GLIBC version check failed (> GLIBC_{max_label}): {", ".join(sorted(set(bad)))}')
    return sorted(found, key=lambda name: tuple(int(p) for p in name[6:].split('.')))


def check_arm_elf(binary: Path) -> None:
    hdr = binary.read_bytes()[:20]
    if len(hdr) < 20 or hdr[:4] != b'\x7fELF' or hdr[4] != 1 or hdr[5] != 1:
        raise SystemExit(f'{binary} is not a 32-bit little-endian ELF')
    machine = int.from_bytes(hdr[18:20], 'little')
    if machine != 40:  # EM_ARM
        raise SystemExit(f'{binary} has ELF machine {machine}, expected EM_ARM (40)')


def main() -> int:
    parser = argparse.ArgumentParser(description='Build and stage the Lane 4 native-app-starter package.')
    parser.add_argument(
        '--arm-runtime',
        type=Path,
        default=Path(os.environ['ALVIDAA_ARM_RUNTIME'])
        if os.environ.get('ALVIDAA_ARM_RUNTIME')
        else (ROOT / 'firmware/arm-runtime'),
        help='Bootlin ARMv7 runtime directory from setup-arm-runtime.py (or set ALVIDAA_ARM_RUNTIME)',
    )
    parser.add_argument(
        '--cc',
        default=None,
        help='Override compiler (e.g. cc for host compile check; skips ARM ELF/GLIBC check)',
    )
    parser.add_argument(
        '--output',
        type=Path,
        default=ROOT / 'firmware/directfb-launcher/examples/starter',
        help='Output package directory (default: firmware/directfb-launcher/examples/starter)',
    )
    parser.add_argument(
        '--tarball',
        type=Path,
        default=None,
        help='Optional .tar.gz output path for install-standalone.py install-app',
    )
    args = parser.parse_args()

    out_dir = args.output.resolve()
    bin_dir = out_dir / 'bin'
    bin_dir.mkdir(parents=True, exist_ok=True)
    out_bin = bin_dir / 'starter'

    if args.cc:
        cmd = [args.cc]
        arm_mode = False
    else:
        cmd, _ = resolve_arm_cc(args.arm_runtime.resolve())
        arm_mode = True

    cmd.extend([
        '-std=c11',
        '-O2',
        '-Wall',
        '-Wextra',
        '-Werror',
        '-fPIE',
        '-pie',
        f'-I{DFB_INCLUDE}',
        str(HERE / 'main.c'),
        '-o',
        str(out_bin),
        '-ldl',
        '-lm',
    ])
    subprocess.run(cmd, check=True)
    os.chmod(out_bin, 0o755)

    if arm_mode:
        check_arm_elf(out_bin)
        glibc = check_glibc_versions(out_bin)
    else:
        glibc = []

    shutil.copyfile(HERE / 'app.json', out_dir / 'app.json')
    shutil.copyfile(HERE / 'icon.svg', out_dir / 'icon.svg')

    if args.tarball:
        tb = args.tarball.resolve()
        tb.parent.mkdir(parents=True, exist_ok=True)
        with tarfile.open(tb, 'w:gz') as tf:
            for rel in ('app.json', 'icon.svg', 'bin/starter'):
                tf.add(out_dir / rel, arcname=rel)

    print(json.dumps({
        'ok': True,
        'packageDir': str(out_dir),
        'binary': str(out_bin),
        'bytes': out_bin.stat().st_size,
        'armMode': arm_mode,
        'glibc': glibc,
        'tarball': str(args.tarball.resolve()) if args.tarball else None,
    }, indent=2))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
