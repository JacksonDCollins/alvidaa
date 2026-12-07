#!/usr/bin/env python3
"""Fail closed on C++ runtime imports unsatisfied by the hash-pinned TV library.

This is an offline ELF check, not a loader/emulator and not a GLIBC or vendor
library compatibility claim. Run again on the final artifact before deployment.
"""
import argparse
import hashlib
import json
import os
import re
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
TV_LIBRARY = Path(os.environ.get('ALVIDAA_TV_LIBSTDCXX', str(ROOT / 'firmware/55a7kau-09.09o/native-offline-contracts/libstdc++.so.6')))
TV_SHA256 = '2aee41a630f8fac81b138b08929e1a483da75f117d612858f6f9d257a1fb03b8'


def inspect(path, option):
    return subprocess.check_output(['readelf', '-W', option, str(path)], text=True,
                                   env={**os.environ, 'LC_ALL': 'C'}, stderr=subprocess.PIPE)


def symbols(path):
    result = []
    for line in inspect(path, '--dyn-syms').splitlines():
        fields = line.split()
        if len(fields) >= 8 and re.fullmatch(r'\d+:', fields[0]):
            result.append((fields[4], fields[5], fields[6], fields[7]))
    if not result:
        raise ValueError(f'No dynamic symbols: {path}')
    return result


def runtime_versions(path):
    """Version needs owned by libstdc++, including non-CXXABI/GLIBCXX names."""
    owner = None
    versions = set()
    for line in inspect(path, '--version-info').splitlines():
        match = re.search(r'File: (\S+)', line)
        if match:
            owner = match[1]
        match = re.search(r'Name: (\S+).*Version: (\d+)', line)
        if match and owner == 'libstdc++.so.6':
            versions.add(match[1])
    return versions


def check_abi(candidate, library=TV_LIBRARY, expected_sha256=TV_SHA256):
    # Read external paths once. Every metadata read and receipt hash below uses
    # these private copies, never a pathname another build can replace.
    candidate_bytes = Path(candidate).read_bytes()
    library_bytes = Path(library).read_bytes()
    with tempfile.TemporaryDirectory(prefix='cxx-abi-snapshot-') as directory:
        candidate_copy = Path(directory) / 'candidate.elf'
        library_copy = Path(directory) / 'runtime.elf'
        for path, data in ((candidate_copy, candidate_bytes), (library_copy, library_bytes)):
            path.write_bytes(data)
            path.chmod(0o400)
        return _check_snapshot(candidate_copy, library_copy, expected_sha256)


def _check_snapshot(candidate, library, expected_sha256):
    candidate, library = Path(candidate), Path(library)
    digest = hashlib.sha256(library.read_bytes()).hexdigest()
    if expected_sha256 is not None and digest != expected_sha256:
        raise ValueError(f'TV libstdc++ hash mismatch: {digest}')
    exports, defaults = set(), set()
    for binding, visibility, index, name in symbols(library):
        if index == 'UND' or binding not in ('GLOBAL', 'WEAK', 'UNIQUE') or visibility not in ('DEFAULT', 'PROTECTED'):
            continue
        exports.add(name.replace('@@', '@'))
        if '@' not in name or '@@' in name:
            defaults.add(name.split('@')[0])
    required_versions = runtime_versions(candidate)
    available_versions = {name.split('@', 1)[1] for name in exports if '@' in name}
    missing = {f'version {v}' for v in required_versions - available_versions}
    required = set()
    for _binding, _visibility, index, name in symbols(candidate):
        base, _, version = name.replace('@@', '@').partition('@')
        runtime = version in required_versions or version.startswith(('GLIBCXX_', 'CXXABI_'))
        # Include weak imports, and versioned COPY relocations (defined symbols).
        if runtime:
            required.add(base + '@' + version)
            if base + '@' + version not in exports:
                missing.add(base + '@' + version)
        elif index == 'UND' and not version and (base in defaults or base.startswith(('_Z', '__cxa_', '__gxx_'))):
            required.add(base)
            if base not in defaults:
                missing.add(base)
    if missing:
        raise ValueError('Unsatisfied TV C++ runtime requirements: ' + ', '.join(sorted(missing)))
    return {'status': 'compatible', 'librarySha256': digest,
            'candidateSha256': hashlib.sha256(candidate.read_bytes()).hexdigest(),
            'requiredSymbols': sorted(required), 'requiredVersions': sorted(required_versions)}


# GCC 6.1+ std::thread (needed by alvidaa-ui) imports GLIBCXX_3.4.22; VIDAA ARMv7 ships >= 3.4.25/3.4.28.
MAX_GLIBCXX_VERSION = (3, 4, 22)
MAX_CXXABI_VERSION = (1, 3, 9)
MAX_CXXABI_ARM_VERSION = (1, 3, 3)


def _parse_version_tuple(suffix):
    if not re.fullmatch(r'\d+(?:\.\d+)*', suffix):
        return None
    return tuple(int(part) for part in suffix.split('.'))


def _version_allowed(version, max_glibcxx, max_cxxabi, max_cxxabi_arm):
    for prefix, ceiling in (
        ('GLIBCXX_', max_glibcxx),
        ('CXXABI_ARM_', max_cxxabi_arm),
        ('CXXABI_', max_cxxabi),
    ):
        if version.startswith(prefix):
            parsed = _parse_version_tuple(version[len(prefix):])
            return parsed is not None and parsed <= ceiling
    return False


def check_abi_ceiling(candidate,
                      max_glibcxx=MAX_GLIBCXX_VERSION,
                      max_cxxabi=MAX_CXXABI_VERSION,
                      max_cxxabi_arm=MAX_CXXABI_ARM_VERSION):
    """Verify C++ runtime version imports stay within the universal VIDAA ARMv7 ABI floor.

    Used when no target TV libstdc++.so.6 binary is available locally; still rejects
    newer GLIBCXX/CXXABI symbols (such as GCC 15 __cxa_call_terminate@CXXABI_1.3.15)
    and any unknown libstdc++ version namespaces.
    """
    candidate_bytes = Path(candidate).read_bytes()
    with tempfile.TemporaryDirectory(prefix='cxx-abi-ceiling-') as directory:
        candidate_copy = Path(directory) / 'candidate.elf'
        candidate_copy.write_bytes(candidate_bytes)
        candidate_copy.chmod(0o400)
        required_versions = runtime_versions(candidate_copy)
        bad_versions = {
            f'version {v}' for v in required_versions
            if not _version_allowed(v, max_glibcxx, max_cxxabi, max_cxxabi_arm)
        }
        required = set()
        bad_symbols = set()
        for _binding, _visibility, index, name in symbols(candidate_copy):
            base, _, version = name.replace('@@', '@').partition('@')
            runtime = version in required_versions or version.startswith(('GLIBCXX_', 'CXXABI_'))
            if runtime:
                sym = base + '@' + version
                required.add(sym)
                if not _version_allowed(version, max_glibcxx, max_cxxabi, max_cxxabi_arm):
                    bad_symbols.add(sym)
            elif index == 'UND' and not version and base.startswith(('_Z', '__cxa_', '__gxx_')):
                required.add(base)
        violations = sorted(bad_versions | bad_symbols)
        if violations:
            raise ValueError('C++ runtime requirements exceed VIDAA ABI ceiling: ' + ', '.join(violations))
        return {
            'status': 'compatible',
            'mode': 'version-ceiling',
            'maxGlibcxx': 'GLIBCXX_' + '.'.join(str(p) for p in max_glibcxx),
            'maxCxxabi': 'CXXABI_' + '.'.join(str(p) for p in max_cxxabi),
            'maxCxxabiArm': 'CXXABI_ARM_' + '.'.join(str(p) for p in max_cxxabi_arm),
            'candidateSha256': hashlib.sha256(candidate_bytes).hexdigest(),
            'requiredSymbols': sorted(required),
            'requiredVersions': sorted(required_versions),
        }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('candidate', type=Path)
    parser.add_argument('--tv-libstdcxx', type=Path,
                        help='Target TV libstdc++.so.6 to verify against (skips 55A7KAU SHA-256 pin unless --tv-libstdcxx-sha256 is also given)')
    parser.add_argument('--tv-libstdcxx-sha256',
                        help='Optional expected SHA-256 hex digest for --tv-libstdcxx')
    parser.add_argument('--ceiling-only', action='store_true',
                        help='Check against the universal VIDAA ARMv7 GLIBCXX/CXXABI version ceiling without needing a TV libstdc++.so.6 dump')
    args = parser.parse_args()
    try:
        if args.ceiling_only:
            receipt = check_abi_ceiling(args.candidate)
        elif args.tv_libstdcxx is not None:
            receipt = check_abi(args.candidate, library=args.tv_libstdcxx, expected_sha256=args.tv_libstdcxx_sha256)
        elif TV_LIBRARY.is_file():
            receipt = check_abi(args.candidate)
        else:
            receipt = check_abi_ceiling(args.candidate)
        print(json.dumps(receipt, indent=2))
    except (ValueError, OSError, subprocess.CalledProcessError) as error:
        parser.exit(1, f'C++ ABI guard: {error}\n')


if __name__ == '__main__':
    main()
