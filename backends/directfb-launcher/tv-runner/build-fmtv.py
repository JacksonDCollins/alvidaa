"""Build a separate native Free My TV candidate; never replace the accepted binary."""
from pathlib import Path
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import runpy

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--output', type=Path, help='Output directory (default: firmware/directfb-launcher/<name>)')
parser.add_argument('--native-ui', action='store_true', help='Build the C++ alvidaa UI, without a JavaScript UI worker')
parser.add_argument('--arm-runtime', type=Path, default=Path(os.environ.get('ALVIDAA_ARM_RUNTIME', '')),
                    help='ARMv7 cross-toolchain/sysroot directory (or set ALVIDAA_ARM_RUNTIME)')
parser.add_argument('--vendor-headers', type=Path,
                    default=Path(os.environ.get('ALVIDAA_VENDOR_HEADERS', str(ROOT / 'firmware/55a7kau-09.09o/linux-gui-recon/vendor-source'))),
                    help='Private vendor DirectFB headers directory (or set ALVIDAA_VENDOR_HEADERS)')
args = parser.parse_args()
if not str(args.arm_runtime):
    raise SystemExit('Specify --arm-runtime or set ALVIDAA_ARM_RUNTIME to your ARMv7 sysroot/toolchain directory')
BUILD = (args.output or ROOT / 'firmware/directfb-launcher' / ('alvidaa-candidate' if args.native_ui else 'fmtv-candidate')).resolve()
ARCHIVE = args.arm_runtime.resolve()
SYSROOT = ARCHIVE / 'sysroot'
TRIPLE = 'arm-buildroot-linux-gnueabihf'
BIN = ARCHIVE / 'bootlin/armv7-eabihf--glibc--stable-2026.08-1/bin'
LIB = SYSROOT / 'usr/lib/arm-linux-gnueabihf'
CXX_INCLUDE = SYSROOT / 'usr/include/c++/15.3.0'
HB = ARCHIVE / 'sources/qtbase-everywhere-src-6.12.0/src/3rdparty/harfbuzz-ng'
VENDOR = args.vendor_headers.resolve()
SOURCE = ROOT / 'backends/directfb-launcher'
COMPAT = SOURCE / 'runtime_compat'
GNU_ABI = ARCHIVE / 'sources/gcc-15.3.0/libstdc++-v3/libsupc++'
check_abi = runpy.run_path(str(COMPAT / 'check_cxx_abi.py'))['check_abi']
if shutil.disk_usage(HERE).free < 8 * 1024**3:
    raise SystemExit('Host disk reserve not met')
mem = dict(line.split(':', 1) for line in Path('/proc/meminfo').read_text().splitlines())
if int(mem['MemAvailable'].split()[0]) < 4 * 1024**2:
    raise SystemExit('Host memory reserve not met')
BUILD.mkdir(parents=True, exist_ok=True)
(BUILD/'build.json').unlink(missing_ok=True)  # Never retain a stale success receipt.
common = ['--sysroot='+str(SYSROOT), '-isystem', str(SYSROOT/'usr/include/arm-linux-gnueabihf'),
          '-B'+str(LIB)+'/', '-L'+str(LIB), '-L'+str(SYSROOT/'lib/arm-linux-gnueabihf'),
          '-I'+str(VENDOR/'include'), '-I'+str(VENDOR/'lib'), '-I'+str(SYSROOT/'usr/include/freetype2'),
          '-I'+str(HB/'src'), '-O2', '-fPIE', '-ffunction-sections', '-fdata-sections', '-pthread']
cxx = ['-nostdinc++', '-isystem', str(CXX_INCLUDE), '-isystem', str(CXX_INCLUDE/TRIPLE),
       '-isystem', str(CXX_INCLUDE/'backward')]
hb_obj = BUILD/'harfbuzz.o'
hb_command = [str(BIN/(TRIPLE+'-g++'))]+common+cxx+['-std=gnu++17', '-DHAVE_FREETYPE', '-DHAVE_PTHREAD',
    '-fno-exceptions', '-fno-rtti', '-c', str(HB/'src/harfbuzz.cc'), '-o', str(hb_obj)]
# Reuse only the exact command + source tree identity, not a timestamp-only cache.
hb_sources = {str(p.relative_to(HB)): hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted((HB/'src').rglob('*')) if p.is_file()}
identity = hashlib.sha256(json.dumps([hb_command, hb_sources],sort_keys=True).encode()).hexdigest()
receipt = BUILD/'harfbuzz.identity'
if not hb_obj.exists() or not receipt.exists() or receipt.read_text()!=identity:
    subprocess.run(hb_command,check=True,timeout=300)
    receipt.write_text(identity)
units = []
sources = ['model.c','draw.c','window.c','process_gate.c','fmtv/raster.c','fmtv/present.c','native_replacement.cpp',
           'runtime_compat/cxa_call_terminate.cpp']
if args.native_ui:
    sources += ['alvidaa/shell.cpp', 'alvidaa/presentation.cpp', 'alvidaa/c_api.cpp']
for name in sources:
    cpp = name.endswith('.cpp')
    obj = BUILD/(name.replace('/','-')+'.o')
    command = [str(BIN/(TRIPLE+('-g++' if cpp else '-gcc')))]+common+['-DALVIDAA_FMTV','-D_POSIX_C_SOURCE=200809L','-Wall','-Wextra','-Werror']
    if args.native_ui:
        command += ['-DALVIDAA_NATIVE_UI']
    command += cxx+['-std=gnu++11'] if cpp else ['-std=c11']
    if name == 'runtime_compat/cxa_call_terminate.cpp':
        command += ['-I'+str(GNU_ABI)]
    subprocess.run(command+['-c',str(SOURCE/name),'-o',str(obj)],check=True,timeout=60)
    units.append(str(obj))
archives = [str(LIB/n) for n in ['libfreetype.a','libpng16.a','libz.a','libbz2.a','libbrotlidec.a','libbrotlicommon.a']]
binary = BUILD/'native-replacement-fmtv'
subprocess.run([str(BIN/(TRIPLE+'-g++'))]+common+cxx+units+[str(hb_obj),'-Wl,--start-group']+archives+
    ['-Wl,--version-script='+str(COMPAT/'local.map'),'-Wl,--end-group','-lm','-lpthread','-ldl','-pie','-Wl,--gc-sections','-Wl,-z,relro,-z,now',
     '-Wl,--dynamic-linker=/lib/ld-linux-armhf.so.3','-o',str(binary)],check=True,timeout=60)
abi_receipt = check_abi(binary)  # Mandatory: no success manifest on ABI failure.
manifest = {'cxxAbi': abi_receipt, 'runtimeCompatInputs': {
    str(p): hashlib.sha256(p.read_bytes()).hexdigest() for p in
    [COMPAT/'cxa_call_terminate.cpp', COMPAT/'local.map', COMPAT/'check_cxx_abi.py', GNU_ABI/'unwind-cxx.h']}, 'ui':'native-alvidaa' if args.native_ui else 'free-my-tv','sceneOpcodes':8,'bytes':binary.stat().st_size,'sha256':hashlib.sha256(binary.read_bytes()).hexdigest(),
            'harfbuzzSourceIdentity':identity,'staticLibraries':{Path(p).name:hashlib.sha256(Path(p).read_bytes()).hexdigest() for p in archives}}
(BUILD/'build.json').write_text(json.dumps(manifest,indent=2)+'\n')
print(json.dumps(manifest))
