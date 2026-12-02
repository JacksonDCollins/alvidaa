"""Authorized bounded RAM-only UI trial. No wake/reboot/persistent startup."""
from pathlib import Path
import argparse
import base64
import datetime
import gzip
import hashlib
import json
import os
import runpy
import shlex
import shutil
import subprocess
import tempfile
import threading
import time
from collections import deque
from navigation_capture import NavigationCaptures

B = Path(__file__).resolve().parent
ROOT = Path.cwd()
parser = argparse.ArgumentParser()
parser.add_argument('--execute', action='store_true')
parser.add_argument('--interactive', action='store_true', help='Physical remote only; host lease and explicit stop, no session deadline')
parser.add_argument('--status-only', action='store_true')
parser.add_argument('--plex-trial', action='store_true', help='One bounded injected native Shell Plex round trip; no physical remote or screenshot qualification')
parser.add_argument('--app-trial', metavar='ID', help='The bounded native Shell app round trip for one catalog browser app ID or native family ID 1, 2, 3, 38, 193, 2105 (42 = --plex-trial): tile select, activation, 8 s hold, exit, generation-2 redraw')
parser.add_argument('--navigation-only', action='store_true', help='Bounded private Down/Select screenshot trial; no app/source/settings actions')
parser.add_argument('--settings-trial', action='store_true', help='One bounded native volume step (R to R+/-1) through the Controller/adapter path; no app/source actions')
parser.add_argument('--settings-expect', type=int, help='Settings trial only: fail unless the fresh process reads this volume first')
parser.add_argument('--settings-target', type=int, help='Settings trial only: target volume; must differ from the read value by exactly 1')
parser.add_argument('--source-trial', action='store_true', help='One bounded native input switch through the Dock tile path, 5 s hold, injected Home return; no app/settings actions')
parser.add_argument('--source-input', choices=['TV', 'AVS', 'HDMI1', 'HDMI2', 'HDMI3'], help='Source trial only: input to select (default: the model current input; must be in the model input list)')
parser.add_argument('--journey-trial', action='store_true', help='One native process: current input view, Plex (42) round trip, the same input again, 9Now (1671) round trip; injected Home/owned exits, bounded 150 s')
parser.add_argument('--candidate', type=Path, default=ROOT / 'firmware/directfb-launcher/alvidaa-candidate')
parser.add_argument('--gpu-swap-interval', type=int, choices=range(10), default=None, help='Sets ALVIDAA_GPU_SWAP_INTERVAL for the UI process (eglSwapInterval; unset leaves the driver default)')
parser.add_argument('--gpu-finish', action='store_true', help='Sets ALVIDAA_GPU_FINISH=1: glFinish before each swap so record/submit/swap times are honest (adds its own delay)')
parser.add_argument('--baseline-dir', type=Path, default=Path(os.environ.get('ALVIDAA_DIRECTFB_BASELINE', str(ROOT / 'firmware/55a7kau-09.09o/directfb-launcher'))),
                    help='Directory containing private independence-audit-002 and native-baseline-001 JSONs')
parser.add_argument('--host', default=os.environ.get('TV_HOST', '192.168.0.11'), help='TV IP/host (or set TV_HOST)')
parser.add_argument('--port', default=os.environ.get('TV_PORT', '2222'), help='TV SSH port (or set TV_PORT)')
parser.add_argument('--key', default=os.environ.get('TV_KEY', 'server/keys/tv_root_ed25519'), help='TV SSH key (or set TV_KEY)')
parser.add_argument('--known-hosts', default=os.environ.get('TV_KNOWN_HOSTS', '/tmp/known_tv'), help='Strict known_hosts file (or set TV_KNOWN_HOSTS)')
parser.add_argument('--bundle', type=Path, help='Export an offline bundle to a new directory; never contacts the TV')
parser.add_argument('--catalog', type=Path, help='Import a local app/input snapshot as data only')
parser.add_argument('--art-root', type=Path, help='Local captured icon directory; no URL fetching')
args = parser.parse_args()
if args.app_trial is not None and (args.plex_trial or not args.app_trial.isascii() or not args.app_trial.isdigit()
                                   or args.app_trial.startswith('0') or len(args.app_trial) > 16):
    parser.error('--app-trial takes one numeric catalog app ID and excludes --plex-trial')
# --app-trial 42 is the Plex trial; every Plex-trial rule applies to any app trial.
trial_app = '42' if args.plex_trial else args.app_trial
app_trial = trial_app is not None
if app_trial and (not args.execute or args.navigation_only or args.settings_trial or args.source_trial or args.interactive or args.status_only or args.bundle):
    parser.error('--plex-trial/--app-trial requires --execute and excludes other trial modes/--bundle')
if args.navigation_only and (not args.execute or args.settings_trial or args.source_trial or args.interactive or args.status_only or args.bundle):
    parser.error('--navigation-only requires --execute and excludes --settings-trial/--source-trial/--interactive/--status-only/--bundle')
if args.settings_trial and (not args.execute or args.source_trial or args.interactive or args.status_only or args.bundle):
    parser.error('--settings-trial requires --execute and excludes other trial modes/--bundle')
if (args.settings_expect is not None or args.settings_target is not None) and not args.settings_trial:
    parser.error('--settings-expect/--settings-target require --settings-trial')
for value in [args.settings_expect, args.settings_target]:
    if value is not None and not 0 <= value <= 100:
        parser.error('Settings trial volumes must be within the 0..100 volume contract')
if args.settings_expect is not None and args.settings_target is not None and abs(args.settings_expect - args.settings_target) != 1:
    parser.error('--settings-target must differ from --settings-expect by exactly 1')
if args.source_trial and (not args.execute or args.interactive or args.status_only or args.bundle):
    parser.error('--source-trial requires --execute and excludes other trial modes/--bundle')
if args.source_input is not None and not args.source_trial:
    parser.error('--source-input requires --source-trial')
if args.journey_trial and (not args.execute or app_trial or args.navigation_only or args.settings_trial or args.source_trial
                           or args.interactive or args.status_only or args.bundle):
    parser.error('--journey-trial requires --execute and excludes other trial modes/--bundle')
if args.interactive and (not args.execute or args.status_only or args.bundle):
    parser.error('--interactive requires --execute and excludes --status-only/--bundle')
if args.bundle and args.execute:
    parser.error('--bundle cannot be combined with --execute')
assert shutil.disk_usage(ROOT).free >= 8 * 1024**3
memory = dict(line.split(':', 1) for line in Path('/proc/meminfo').read_text().splitlines())
assert int(memory['MemAvailable'].split()[0]) >= 4 * 1024**2
candidate = args.candidate.resolve()
receipt = json.loads((candidate / 'build.json').read_text())
native_ui = receipt.get('ui') == 'native-alvidaa'
if not native_ui:
    parser.error('Only native alvidaa candidates (ui: native-alvidaa) are supported')
if args.art_root and not args.catalog:
    parser.error('--art-root requires --catalog')
if args.execute and not (args.interactive or args.status_only or args.navigation_only or app_trial or args.settings_trial or args.source_trial or args.journey_trial):
    parser.error('Native alvidaa execution requires --interactive, --status-only, --navigation-only, --plex-trial, --app-trial, --settings-trial, --source-trial or --journey-trial')
assert receipt.get('sceneOpcodes', 0) >= 8, 'Rebuild the renderer for the current native UI operations'
binary = (candidate / 'native-replacement-fmtv').read_bytes()
assert hashlib.sha256(binary).hexdigest() == receipt['sha256']
# Recheck the chosen artifact before packaging or any target interaction.
abi_check = runpy.run_path(str(ROOT / 'backends/directfb-launcher/runtime_compat/check_cxx_abi.py'))['check_abi']
abi_receipt = abi_check(candidate / 'native-replacement-fmtv')
if abi_receipt['candidateSha256'] != hashlib.sha256(binary).hexdigest():
    raise ValueError('ABI-checked binary differs from trial payload')

with tempfile.TemporaryDirectory(prefix='fmtv-trial-bundle-') as temporary:
    bundle = Path(temporary)
    assets = bundle / 'assets'
    subprocess.run(['node', '-e', "require('./backends/directfb-launcher/alvidaa/assets.cjs').prepareAssets(process.argv[1],{catalog:process.argv[2]||undefined,artRoot:process.argv[3]||undefined})", str(assets), str(args.catalog.resolve()) if args.catalog else '', str(args.art_root.resolve()) if args.art_root else ''], check=True, timeout=90)
    env = dict(os.environ, CGO_ENABLED='0', GOOS='linux', GOARCH='arm', GOARM='7')
    asset_manifest = json.loads((assets / 'assets.json').read_text())
    # This is a bounded native image-data decoder, not a UI/controller worker.
    subprocess.run(['go', 'build', '-trimpath', '-ldflags=-s -w', '-o', str(assets / 'image-asset'), str(ROOT / 'backends/directfb-launcher/fmtv/image/main.go')], env=env, check=True, timeout=90)
    image = (assets / 'image-asset').read_bytes()
    asset_manifest['files']['image-asset'] = {'bytes': len(image), 'sha256': hashlib.sha256(image).hexdigest()}
    (assets / 'assets.json').write_text(json.dumps(asset_manifest) + '\n')
    (assets / 'native-replacement').write_bytes(binary)
    records = []
    for file in sorted(p for p in bundle.rglob('*') if p.is_file()):
        body = file.read_bytes()
        if not body:
            continue
        name = file.relative_to(bundle).as_posix()
        records.append({'name': name, 'bytes': len(body), 'sha256': hashlib.sha256(body).hexdigest(), 'mode': 0o550 if name == 'assets/image-asset' else 0o440})
    assert len(records) <= 512 and sum(r['bytes'] for r in records) <= 64 * 1024**2
    baseline_dir = args.baseline_dir.resolve()
    manifest = json.loads((baseline_dir / 'independence-audit-002/query-build.json').read_text())
    manifest['executable'] = {'sha256': receipt['sha256'], 'bytes': len(binary)}
    baseline = json.loads((baseline_dir / 'native-baseline-001/baseline.json').read_text())['assets']
    backend = Path('backends/directfb-launcher')
    data = {'manifest': manifest, 'binary': '', 'guardScript': (B / 'fmtv-guard.sh').read_text(), 'busyboxHash': 'dad4234d95f38f69eb4b33659e66e75bc503add60449e31d6d5f1e2e3e5c272f',
            'graphicsPins': [x for x in baseline if any(s in x['path'] for s in ['libdirectfb', 'libfusion-', 'libdirect-'])],
            'restoreScript': (B / 'restore-stock.cjs').read_text(), 'nativePlex': True, 'nativeExit': not (args.status_only or args.navigation_only or args.settings_trial or args.source_trial),
            'plexTrial': app_trial, 'plexTrialSource': (B / 'plex-trial.cjs').read_text() if app_trial else None, 'trialApp': trial_app,
            'navigationOnly': args.navigation_only, 'navigationTrial': (B / 'navigation-trial.cjs').read_text() if args.navigation_only else None,
            'settingsTrial': args.settings_trial, 'settingsTrialSource': (B / 'settings-trial.cjs').read_text() if args.settings_trial else None,
            'settingsExpect': args.settings_expect, 'settingsTarget': args.settings_target,
            'sourceTrial': args.source_trial, 'sourceTrialSource': (B / 'source-trial.cjs').read_text() if args.source_trial else None,
            'sourceInput': args.source_input,
            'journeyTrial': args.journey_trial, 'journeyTrialSource': (B / 'journey-trial.cjs').read_text() if args.journey_trial else None,
            'nativeBack': False, 'nativeCycles': 1 if app_trial or args.journey_trial else 2, 'interactive': args.interactive, 'statusOnly': args.status_only, 'gpuSwapInterval': args.gpu_swap_interval, 'gpuFinish': args.gpu_finish, 'fmtv': True, 'nativeAlvidaa': native_ui, 'uiFiles': records,
            'nativeService': (backend / 'native_service.cjs').read_text(), 'nativeAppProfile': (backend / 'native_app_profile.cjs').read_text(),
            'plexProfile': (backend / 'native_plex_profile.cjs').read_text(),
            'nativeCatalog': (backend / 'native_catalog.cjs').read_text() if native_ui else None,
            'nativeArtwork': (backend / 'native_artwork.cjs').read_text() if native_ui else None,
            'appMessages': (backend / 'native_app_message.cjs').read_text()}
    script = (B / 'takeover.cjs').read_text().replace('__DATA__', json.dumps(data))
    header = json.dumps({'interactive': args.interactive, 'navigationOnly': args.navigation_only, 'script': script, 'upload': (backend / 'fmtv/upload.cjs').read_text()}) + '\n'
    print(json.dumps({'mode': 'plex-trial' if args.plex_trial else 'app-trial' if app_trial else 'settings-trial' if args.settings_trial else 'source-trial' if args.source_trial else 'journey-trial' if args.journey_trial else 'navigation-only' if args.navigation_only else 'offline-native' if native_ui and not args.execute else 'interactive' if args.interactive else 'status' if args.status_only else 'two-cycle', 'files': len(records), 'bundleBytes': sum(r['bytes'] for r in records),
                      'bootstrapBytes': len(header), 'binarySha256': receipt['sha256'], 'execute': args.execute}), flush=True)
    if args.bundle:
        output = args.bundle.resolve()
        shutil.copytree(bundle, output)
        (output / 'files.json').write_text(json.dumps({'ui': receipt.get('ui', 'free-my-tv'), 'sceneOpcodes': 8, 'binarySha256': receipt['sha256'], 'files': records}, indent=2) + '\n')
        print('Offline bundle: ' + str(output), flush=True)
    if not args.execute:
        raise SystemExit(0)
    ssh = ['ssh', '-oBatchMode=yes', '-oStrictHostKeyChecking=yes', '-oUserKnownHostsFile=' + args.known_hosts, '-oConnectTimeout=5',
           '-p', str(args.port), '-i', args.key, 'root@' + args.host]
    command = 'LD_LIBRARY_PATH=/lib:/usr/local/lib:/basic/lib /opt/pkgs/tv.vidaa.app.phoenix/bin/phoenix --expose-gc -e ' + shlex.quote((B / 'fmtv-bootstrap.cjs').read_text())
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%SZ')
    trials_dir = ROOT / 'firmware/directfb-launcher/trials'
    trials_dir.mkdir(parents=True, exist_ok=True, mode=0o700)
    prefix = trials_dir / ('fmtv-' + stamp)
    private = ROOT / 'server/keys/native-plex-profile/trials'
    private.mkdir(parents=True, exist_ok=True, mode=0o700)
    log_path = private / (prefix.name + '.jsonl')
    error_path = private / (prefix.name + '.stderr')
    events = deque(maxlen=4096)
    first_frame_seen = False
    stop_path = private / (prefix.name + '.stop')
    if args.interactive:
        print('Stop file: ' + str(stop_path), flush=True)
    with log_path.open('x') as log, error_path.open('x') as errors:
        log_path.chmod(0o600)
        error_path.chmod(0o600)
        process = subprocess.Popen(ssh + [command], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errors, text=True)
        assert process.stdin is not None and process.stdout is not None
        writer = None
        upload_errors = []
        capture_errors = []
        captures = NavigationCaptures() if args.navigation_only else None
        upload_complete = threading.Event()
        session_done = threading.Event()
        def send_files():
            assert process.stdin is not None
            try:
                for index, record in enumerate(records):
                    with (bundle / record['name']).open('rb') as file:
                        offset = 0
                        while chunk := file.read(32768):
                            process.stdin.write(json.dumps({'type': 'file', 'index': index, 'offset': offset, 'data': base64.b64encode(chunk).decode()}) + '\n')
                            offset += len(chunk)
                process.stdin.write('{"type":"end"}\n')
                process.stdin.flush()
                while args.interactive and not session_done.is_set() and process.poll() is None:
                    stop = stop_path.exists()
                    process.stdin.write(json.dumps({'type': 'stop' if stop else 'heartbeat'}) + '\n')
                    process.stdin.flush()
                    if stop or session_done.wait(2):
                        break
                if not args.navigation_only:
                    process.stdin.close()
            except (BrokenPipeError, OSError, ValueError) as error:
                if not args.interactive or (not session_done.is_set() and process.poll() is None):
                    upload_errors.append(type(error).__name__)
            finally:
                upload_complete.set()
        try:
            process.stdin.write(header)
            process.stdin.flush()
            for line in process.stdout:
                if args.interactive and log.tell() > 16 * 1024**2:
                    log.seek(0)
                    log.truncate()
                log.write(line)
                log.flush()
                try:
                    event = json.loads(line)
                except ValueError:
                    continue
                events.append(event)
                first_frame_seen |= event.get('stage') == 'first-frame'
                if not args.interactive or event.get('stage') not in ['redraw', 'private-apm']:
                    print(event.get('stage', 'unknown'), flush=True)
                if event.get('stage') == 'ui-upload-ready':
                    assert writer is None, 'Duplicate upload request'
                    writer = threading.Thread(target=send_files, daemon=True)
                    writer.start()
                if event.get('stage') in ('stage-removed', 'preparation-error', 'upload-error') or (
                    event.get('stage') == 'stock-recovery' and not (event.get('recovered') or {}).get('ok')
                ):
                    session_done.set()
                if event.get('stage') in ['preparation-error', 'upload-error'] and writer is None and not process.stdin.closed:
                    process.stdin.close()
                if captures is not None:
                    try:
                        captures.observe(event)
                        if event.get('stage') in ['navigation-completed', 'trial-error', 'preparation-error', 'upload-error', 'stock-recovery'] and not process.stdin.closed:
                            process.stdin.close()
                    except (ValueError, OSError) as error:
                        capture_errors.append(str(error))
                        if not process.stdin.closed:
                            process.stdin.close()
                if event.get('stage') in ['capture-now', 'capture-after-key']:
                    suffix = '-during' if event['stage'] == 'capture-now' else '-navigation' if args.navigation_only else '-returned'
                    def capture_image(output_prefix):
                        return subprocess.run(['python3', '/tmp/alvidaa-capture.py', str(output_prefix)], capture_output=True, text=True, timeout=20)  # noqa: S108 - existing parent-provisioned helper
                    if captures is not None:
                        acknowledgment = {'type': 'capture-ack', 'request': event.get('request'), 'ok': False}
                        try:
                            if not upload_complete.wait(timeout=5) or upload_errors:
                                raise ValueError('capture before upload completion')
                            acknowledgment = captures.capture(event, str(private / prefix.name) + suffix, capture_image)
                        except (ValueError, OSError, subprocess.TimeoutExpired) as error:
                            capture_errors.append(type(error).__name__ + ': ' + str(error))
                        try:
                            process.stdin.write(json.dumps(acknowledgment) + '\n')
                            process.stdin.flush()
                        except (BrokenPipeError, OSError, ValueError) as error:
                            capture_errors.append('capture acknowledgment transport: ' + type(error).__name__)
                        continue
                    try:
                        capture = capture_image(str(private / prefix.name) + suffix)
                        (private / (prefix.name + suffix + '.capture')).write_text(capture.stdout + capture.stderr)
                    except subprocess.TimeoutExpired:
                        print('capture-timeout; no reset attempted', flush=True)
            process.wait(timeout=30)
        finally:
            session_done.set()
            if process.poll() is None:
                process.terminate()  # Owned local SSH only; remote guardian restores.
                process.wait(timeout=15)
            if writer is not None:
                writer.join(timeout=15)
                assert not writer.is_alive(), 'Upload sender did not terminate'
            if not process.stdin.closed:
                try:
                    process.stdin.close()
                except BrokenPipeError:
                    pass
    recovered = next((x['recovered'] for x in events if x.get('stage') == 'stock-recovery'), None)
    settings_verified = next((x for x in events if x.get('stage') == 'settings-trial-verified'), None)
    source_verified = next((x for x in events if x.get('stage') == 'source-trial-verified'), None)
    journey_steps = [x for x in events if x.get('stage') == 'journey-step' and x.get('result') == 'ok']
    ended = next((x for x in events if x.get('stage') == 'trial-ended'), None)
    failed_trial = next((x for x in events if x.get('stage') == 'trial-error'), {})
    summary = {'firstFrame': first_frame_seen, 'interactive': args.interactive, 'recovery': recovered,
               'rasterDiagnostics': (ended if ended is not None else failed_trial).get('raster', []),
               'staleStages': [x for x in events if x.get('stage') in ('stale-stage', 'stale-stage-error')],
               'stageRemoved': any(x.get('stage') == 'stage-removed' for x in events),
               'trialErrors': [x.get('message') for x in events if x.get('stage') in ['trial-error', 'preparation-error', 'upload-error']],
               'uploadErrors': upload_errors, 'statusOnly': args.status_only, 'navigationOnly': args.navigation_only,
               'plexTrial': args.plex_trial, 'plexCompleted': any(x.get('stage') == 'plex-trial-completed' for x in events),
               'appId': trial_app, 'appCompleted': app_trial and any(x.get('stage') in ['plex-trial-completed', 'app-trial-completed'] and x.get('appId') == trial_app for x in events),
               # Private app messages nobody answered: identifier fields and key names only.
               'appMessagesUnanswered': [x for x in events if x.get('stage') == 'app-message-unanswered'][:64],
               # Native family routes: the model source/status names seen at activation, exit and return.
               'appObserved': [x for x in events if x.get('stage') == 'native-app-observed'][:16],
               # Per launch: which rule returned (launcher, launcher-after-left, state) and why it kept waiting.
               'appReturns': [x for x in events if x.get('stage') in ('native-return', 'native-return-wait')][:64],
               'settingsTrial': args.settings_trial, 'settingsExpect': args.settings_expect, 'settingsTarget': args.settings_target,
               'settingsCompleted': settings_verified is not None, 'settingsBefore': settings_verified.get('before') if settings_verified else None,
               'settingsAfter': settings_verified.get('after') if settings_verified else None,
               'settingsReceipts': [x for x in events if str(x.get('stage', '')).startswith('settings-trial-')],
               'sourceTrial': args.source_trial, 'sourceCompleted': source_verified is not None,
               'sourceInput': source_verified.get('input') if source_verified else args.source_input,
               'sourceReceipts': [x for x in events if str(x.get('stage', '')).startswith(('source-trial-', 'source-model-event', 'source-home', 'source-select'))],
               'journeyTrial': args.journey_trial,
               'journeyCompleted': any(x.get('stage') == 'journey-completed' and x.get('steps') == 4 for x in events),
               'journeySteps': journey_steps,
               'journeyFailures': [x for x in events if x.get('stage') == 'journey-failed'],
               'navigationCompleted': captures.verified() if captures is not None else False,
               'captureReceipts': captures.local if captures is not None else [],
               'remoteCaptureReceipts': captures.remote if captures is not None else [], 'captureErrors': capture_errors, 'resetPolicy': 'no-wake-no-reboot', 'binarySha256': receipt['sha256']}
    summary_path = private / (prefix.name + '.summary.json')
    summary_path.write_text(json.dumps(summary, indent=2) + '\n')
    summary_path.chmod(0o600)
    print(json.dumps(summary), flush=True)
    print('Private evidence:', log_path, flush=True)
    assert not args.plex_trial or (summary['plexCompleted'] and not upload_errors), 'Correlated owned Plex return/view not verified'
    assert not app_trial or (summary['appCompleted'] and not upload_errors), 'Correlated owned app return/view not verified'
    assert not args.settings_trial or (summary['settingsCompleted'] and not upload_errors and abs(summary['settingsAfter'] - summary['settingsBefore']) == 1
                                      and (args.settings_expect is None or summary['settingsBefore'] == args.settings_expect)
                                      and (args.settings_target is None or summary['settingsAfter'] == args.settings_target)), 'Settings read/set/readback not verified'
    assert not args.source_trial or (summary['sourceCompleted'] and not upload_errors
                                    and (args.source_input is None or summary['sourceInput'] == args.source_input)), 'Source switch/return not verified'
    assert not args.journey_trial or (summary['journeyCompleted'] and not upload_errors and not summary['journeyFailures']
                                     and [(x.get('step'), x.get('kind'), x.get('target')) for x in journey_steps][1::2] == [(2, 'app', '42'), (4, 'app', '1671')]
                                     and [(x.get('step'), x.get('kind')) for x in journey_steps] == [(1, 'source'), (2, 'app'), (3, 'source'), (4, 'app')]
                                     and journey_steps[0].get('target') == journey_steps[2].get('target')), 'Journey source/app/source/app round trips not verified'
    assert not args.navigation_only or (summary['navigationCompleted'] and captures is not None and captures.verified() and not capture_errors and not upload_errors), 'Navigation/redraw/capture not verified'
    assert process.returncode == 0 and recovered and recovered['ok'] and summary['stageRemoved'] and not summary['trialErrors'], 'Trial/recovery not verified; stop, never reset'
