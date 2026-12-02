"""Host capture/real-bootstrap integration. Synthetic image files only; no TV."""
import ast
import copy
import io
import json
import struct
import subprocess
import tempfile
import threading
import unittest
from collections import deque
from pathlib import Path
from types import SimpleNamespace

from navigation_capture import NavigationCaptures

HERE = Path(__file__).resolve().parent
NODE_DRIVER = r'''
const {fixture}=require(process.argv[1]),f=fixture();
require('node:readline').createInterface({input:process.stdin}).on('line',line=>{
 let error=null;try{const x=JSON.parse(line);
  if(x.op==='tick')f.tick(x.now);
  else if(x.op==='frame')f.frame(x.step,x.revision);
  else if(x.op==='step')f.context.trial.handle(x.event);
  else if(x.op==='ack')f.send(x.message);
  else if(x.op==='disconnect')f.stdin.emit('end');
  else throw Error('fixture operation');
 }catch(e){error=e.message;}
 console.log(JSON.stringify({error,events:f.output.splice(0),sent:f.sent,done:f.context.trial.done,hostGone:f.context.__fmtvHostGone()}));
});
'''


def synthetic_capture(prefix):
    # Header fixtures, deliberately not a substitute for the helper's ffmpeg decode.
    Path(str(prefix) + '.png').write_bytes(b'\x89PNG\r\n\x1a\n' + struct.pack('>I', 13) + b'IHDR' + struct.pack('>II', 1920, 1080) + b'\x08\x02\x00\x00\x00' + b'\x00' * 4)
    Path(str(prefix) + '.jpg').write_bytes(b'\xff\xd8\xff\xe0\xff\xd9')
    return SimpleNamespace(returncode=0, stdout='synthetic local image fixture\n', stderr='')


def request(phase='dock'):
    return {'stage': 'capture-now' if phase == 'dock' else 'capture-after-key', 'request': {
        'requestId': 'a' * 32 + ':' + phase, 'phase': phase, 'generation': 1,
        'step': 0 if phase == 'dock' else 4, 'page': 0 if phase == 'dock' else 2,
        'shortcut': 0, 'index': 0, 'minDisplayedRevision': 1 if phase == 'dock' else 5}}


class CaptureValidationTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix='navigation-capture-test-')
        self.addCleanup(self.temporary.cleanup)
        self.prefix = Path(self.temporary.name) / 'image'
        self.captures = NavigationCaptures()

    def test_positive_image_receipt_is_bound_and_private_but_not_sufficient(self):
        ack = self.captures.capture(request(), self.prefix, synthetic_capture)
        self.assertTrue(ack['ok'])
        self.assertEqual(ack['request'], request()['request'])
        self.assertEqual(ack['images']['png']['width'], 1920)
        self.assertEqual(len(ack['images']['jpeg']['sha256']), 64)
        for suffix in ['.png', '.jpg', '.capture']:
            self.assertEqual(Path(str(self.prefix) + suffix).stat().st_mode & 0o777, 0o600)
        self.assertFalse(self.captures.verified())

    def test_zero_receipts_cannot_pass_actual_runner_final_assertions(self):
        self.assert_final_rejected(self.captures, completed=True)

    def assert_final_rejected(self, captures, completed=False):
        with self.assertRaises(AssertionError):
            final_assertions(captures, completed)

    def test_subprocess_success_without_files_is_not_a_positive_receipt(self):
        with self.assertRaises(OSError):
            self.captures.capture(request(), self.prefix, lambda _: SimpleNamespace(returncode=0, stdout='', stderr=''))
        self.assertEqual(self.captures.local, [])
        self.assert_final_rejected(self.captures, completed=True)

    def test_failed_or_timed_out_capture_has_no_positive_receipt(self):
        for timeout in [False, True]:
            with self.subTest(timeout=timeout):
                captures = NavigationCaptures()
                def failed(prefix, timeout=timeout):
                    if timeout:
                        raise subprocess.TimeoutExpired('fixture', 20)
                    result = synthetic_capture(prefix)
                    result.returncode = 1
                    return result
                with self.assertRaises((ValueError, subprocess.TimeoutExpired)):
                    captures.capture(request(), str(self.prefix) + str(timeout), failed)
                self.assertEqual(captures.local, [])

    def test_existing_symlink_nonregular_empty_bad_headers_and_dimensions_rejected(self):
        for variant in ['existing', 'symlink', 'directory', 'empty', 'png-header', 'jpeg-header', 'dimensions', 'oversize']:
            with self.subTest(variant=variant):
                prefix = Path(str(self.prefix) + variant)
                png = Path(str(prefix) + '.png')
                if variant == 'existing':
                    png.write_bytes(b'existing')
                def invalid(output, variant=variant, png=png):
                    result = synthetic_capture(output)
                    if variant == 'symlink':
                        png.unlink()
                        png.symlink_to(Path(str(output) + '.jpg'))
                    elif variant == 'directory':
                        png.unlink()
                        png.mkdir()
                    elif variant == 'empty':
                        png.write_bytes(b'')
                    elif variant == 'png-header':
                        png.write_bytes(b'not png')
                    elif variant == 'jpeg-header':
                        Path(str(output) + '.jpg').write_bytes(b'not jpeg')
                    elif variant == 'dimensions':
                        body = bytearray(png.read_bytes())
                        body[16:24] = struct.pack('>II', 640, 360)
                        png.write_bytes(body)
                    elif variant == 'oversize':
                        Path(str(output) + '.jpg').write_bytes(b'x' * 18001)
                    return result
                with self.assertRaises((ValueError, OSError)):
                    NavigationCaptures().capture(request(), prefix, invalid)

    def test_duplicate_wrong_phase_and_unacknowledged_second_request_rejected(self):
        for event in [request('apps'), {**request(), 'stage': 'capture-after-key'}]:
            with self.assertRaises(ValueError):
                NavigationCaptures().capture(event, self.prefix, synthetic_capture)
        self.captures.capture(request(), self.prefix, synthetic_capture)
        for event in [request(), request('apps')]:
            with self.assertRaises(ValueError):
                self.captures.capture(event, str(self.prefix) + 'second', synthetic_capture)

    def test_remote_ack_and_completion_require_exact_local_receipts(self):
        ack = self.captures.capture(request(), self.prefix, synthetic_capture)
        accepted = {'stage': 'navigation-capture-accepted', 'request': ack['request'], 'images': ack['images']}
        wrong = copy.deepcopy(accepted)
        wrong['images']['png']['sha256'] = '0' * 64
        with self.assertRaises(ValueError):
            self.captures.observe(wrong)
        self.captures.observe(accepted)
        with self.assertRaises(ValueError):
            self.captures.observe(accepted)
        with self.assertRaises(ValueError):
            self.captures.observe({'stage': 'navigation-completed', 'captures': self.captures.local})
        self.assert_final_rejected(self.captures, completed=True)


def final_assertions(captures, completed=None, recovered=True, capture_errors=None):
    # Execute the runner's actual final acceptance statements, not a copied predicate.
    tree = ast.parse((HERE / 'run-fmtv.py').read_text())
    statements: list[ast.stmt] = [node for node in ast.walk(tree) if isinstance(node, ast.Assert) and isinstance(node.msg, ast.Constant) and node.msg.value in
                  ['Navigation/redraw/capture not verified', 'Trial/recovery not verified; stop, never reset']]
    assert len(statements) == 2
    namespace = {'args': SimpleNamespace(navigation_only=True), 'summary': {
        'navigationCompleted': captures.verified() if completed is None else completed, 'stageRemoved': True, 'trialErrors': []},
        'captures': captures, 'capture_errors': capture_errors or [], 'upload_errors': [],
        'process': SimpleNamespace(returncode=0), 'recovered': {'ok': recovered}}
    exec(compile(ast.Module(body=statements, type_ignores=[]), '<actual runner assertions>', 'exec'), namespace)  # noqa: S102 - execute only the two trusted source assertions


class CaptureTransportIntegrationTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix='capture-integration-')
        self.addCleanup(self.temporary.cleanup)
        self.captures = NavigationCaptures()
        self.node = subprocess.Popen(['node', '-e', NODE_DRIVER, str(HERE / 'navigation-capture.test.cjs')], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        self.addCleanup(self.close_node)
        self.command(op='frame', step=0)
        result = self.command(op='tick', now=200)
        self.initial = next(e for e in result['events'] if e['stage'] == 'capture-now')

    def close_node(self):
        if self.node.stdin and not self.node.stdin.closed:
            self.node.stdin.close()
        self.node.wait(timeout=5)
        assert self.node.stdout is not None and self.node.stderr is not None
        self.node.stdout.close()
        self.node.stderr.close()

    def command(self, **message):
        assert self.node.stdin is not None and self.node.stdout is not None
        self.node.stdin.write(json.dumps(message) + '\n')
        self.node.stdin.flush()
        line = self.node.stdout.readline()
        self.assertTrue(line, 'host-only bootstrap fixture exited')
        return json.loads(line)

    def local_capture(self, event):
        prefix = Path(self.temporary.name) / event['request']['phase']
        return self.captures.capture(event, prefix, synthetic_capture)

    def accept(self, ack):
        result = self.command(op='ack', message=ack)
        for event in result['events']:
            self.captures.observe(event)
        return result

    def navigate(self, start):
        result = self.command(op='tick', now=start)
        self.assertEqual(len(result['sent']), 1)
        for step in range(1, 5):
            status = {'page': 1 if step <= 2 else 2, 'shortcut': 0, 'index': 0, 'idle': False, 'navigationStep': step, 'revision': step}
            result = self.command(op='step', event={'stage': 'navigation-step', 'generation': 1, 'step': step, 'status': status})
            self.assertIsNone(result['error'])
            self.command(op='frame', step=step)
            result = self.command(op='tick', now=start + step * 100)
        return next(e for e in result['events'] if e['stage'] == 'capture-after-key')

    def test_delayed_reader_real_images_acks_and_completion_with_recovery_required(self):
        delayed = self.command(op='tick', now=23000)
        self.assertEqual(delayed['sent'], [])
        self.assertFalse(delayed['done'])
        initial_ack = self.local_capture(self.initial)
        self.accept(initial_ack)
        final = self.navigate(23001)
        self.assertFalse(self.captures.verified())
        self.accept(self.local_capture(final))
        self.assertFalse(self.captures.verified())  # Remote acknowledgments alone are not completion.
        result = self.command(op='tick', now=24000)
        for event in result['events']:
            self.captures.observe(event)
        self.assertTrue(self.captures.verified())
        final_assertions(self.captures)
        with self.assertRaises(AssertionError):
            final_assertions(self.captures, recovered=False)
        with self.assertRaises(AssertionError):
            final_assertions(self.captures, capture_errors=['failed capture'])

    def test_missing_ack_and_late_reader_cannot_advance_or_complete(self):
        result = self.command(op='tick', now=25200)
        self.assertIn('timeout', result['error'])
        ack = self.local_capture(self.initial)  # A queued request can still produce a valid image locally.
        result = self.accept(ack)
        self.assertTrue(result['hostGone'])
        self.assertEqual(result['sent'], [])
        self.assertFalse(self.captures.verified())
        with self.assertRaises(AssertionError):
            final_assertions(self.captures, completed=True)

    def test_failure_ack_triggers_transport_failure_not_navigation(self):
        result = self.command(op='ack', message={'type': 'capture-ack', 'ok': False, 'request': self.initial['request']})
        self.assertTrue(result['hostGone'])
        self.assertEqual(result['sent'], [])
        self.assertFalse(self.captures.verified())

    def test_stale_initial_ack_during_final_request_is_rejected(self):
        initial_ack = self.local_capture(self.initial)
        self.accept(initial_ack)
        final = self.navigate(400)
        self.local_capture(final)
        result = self.command(op='ack', message=initial_ack)
        self.assertTrue(result['hostGone'])
        self.assertFalse(self.captures.verified())
        with self.assertRaises(AssertionError):
            final_assertions(self.captures, completed=True)


class RunnerEventLoopTests(unittest.TestCase):
    def run_loop(self, variant):
        # Execute the actual runner stdout/capture/ack path with local-only I/O.
        tree = ast.parse((HERE / 'run-fmtv.py').read_text())
        loops = [n for n in ast.walk(tree) if isinstance(n, ast.For) and ast.unparse(n.iter) == 'process.stdout']
        self.assertEqual(len(loops), 1)
        captures = NavigationCaptures()
        queue = deque([request()])
        if variant == 'zero':
            queue = deque([{'stage': 'navigation-completed', 'captures': []}])
        sent = []
        receipts = []

        class Pipe(io.StringIO):
            def write(self, text):
                message = json.loads(text)
                sent.append(message)
                if not message['ok']:
                    queue.append({'stage': 'upload-error', 'message': 'negative capture acknowledgment'})
                    queue.append({'stage': 'stock-recovery', 'recovered': {'ok': True}})
                else:
                    receipt = {k: message[k] for k in ['request', 'images']}
                    receipts.append(receipt)
                    if variant != 'missing-remote':
                        queue.append({'stage': 'navigation-capture-accepted', **receipt})
                    if len(receipts) == 1:
                        queue.append(request('apps'))
                    else:
                        queue.append({'stage': 'navigation-completed', 'captures': receipts})
                        queue.append({'stage': 'stock-recovery', 'recovered': {'ok': True}})
                return super().write(text)

        def stdout():
            while queue:
                yield json.dumps(queue.popleft()) + '\n'

        def run(command, **kwargs):
            self.assertEqual(kwargs['timeout'], 20)
            self.assertEqual(command[:2], ['python3', '/tmp/alvidaa-capture.py'])  # noqa: S108 - verifies existing helper argv, never executed
            if variant == 'timeout':
                raise subprocess.TimeoutExpired('synthetic fixture', 20)
            return synthetic_capture(command[2])

        with tempfile.TemporaryDirectory(prefix='actual-runner-capture-') as directory:
            process = SimpleNamespace(stdin=Pipe(), stdout=stdout())
            namespace = {'process': process, 'args': SimpleNamespace(navigation_only=True, interactive=False),
                         'log': io.StringIO(), 'events': deque(), 'first_frame_seen': False, 'writer': None,
                         'captures': captures, 'capture_errors': [], 'upload_errors': [],
                         'upload_complete': SimpleNamespace(wait=lambda timeout: True),
                         'session_done': threading.Event(),
                         'private': Path(directory), 'prefix': Path('trial'), 'json': json,
                         'subprocess': SimpleNamespace(run=run, TimeoutExpired=subprocess.TimeoutExpired)}
            exec(compile(ast.Module(body=[loops[0]], type_ignores=[]), '<actual runner event loop>', 'exec'), namespace)  # noqa: S102 - trusted source loop with host-only I/O
            return captures, namespace['capture_errors'], sent, process.stdin.closed

    def test_actual_runner_loop_requires_positive_images_and_matching_remote_completion(self):
        captures, errors, sent, closed = self.run_loop('success')
        self.assertTrue(captures.verified())
        self.assertEqual(errors, [])
        self.assertEqual(len(sent), 2)
        self.assertTrue(all(x['ok'] for x in sent))
        self.assertTrue(closed)
        final_assertions(captures)

    def test_actual_runner_loop_timeout_sends_failure_and_closes_after_remote_error(self):
        captures, errors, sent, closed = self.run_loop('timeout')
        self.assertFalse(captures.verified())
        self.assertTrue(errors)
        self.assertEqual(len(sent), 1)
        self.assertFalse(sent[0]['ok'])
        self.assertTrue(closed)

    def test_actual_runner_loop_zero_and_missing_remote_receipts_fail_closed(self):
        for variant in ['zero', 'missing-remote']:
            with self.subTest(variant=variant):
                captures, errors, sent, closed = self.run_loop(variant)
                self.assertFalse(captures.verified())
                self.assertTrue(errors)
                self.assertTrue(closed)
                with self.assertRaises(AssertionError):
                    final_assertions(captures, completed=True)

    def test_actual_runner_loop_sets_session_done_only_on_terminal_stages(self):
        tree = ast.parse((HERE / 'run-fmtv.py').read_text())
        loops = [n for n in ast.walk(tree) if isinstance(n, ast.For) and ast.unparse(n.iter) == 'process.stdout']
        self.assertEqual(len(loops), 1)
        cases = [
            ([{'stage': 'trial-ended'}], False),
            ([{'stage': 'stock-recovery', 'recovered': {'ok': True}}], False),
            ([{'stage': 'stock-recovery', 'recovered': {'ok': True}}, {'stage': 'stage-removed'}], True),
            ([{'stage': 'stock-recovery', 'recovered': {'ok': False}}], True),
            ([{'stage': 'preparation-error', 'message': 'failed'}], True),
            ([{'stage': 'upload-error', 'message': 'failed'}], True),
        ]
        for events_in, expected in cases:
            with self.subTest(events=events_in):
                process = SimpleNamespace(stdin=io.StringIO(), stdout=(json.dumps(e) + '\n' for e in events_in))
                done = threading.Event()
                namespace = {'process': process, 'args': SimpleNamespace(navigation_only=False, interactive=True),
                             'log': io.StringIO(), 'events': deque(), 'first_frame_seen': False, 'writer': None,
                             'captures': None, 'capture_errors': [], 'upload_errors': [],
                             'upload_complete': SimpleNamespace(wait=lambda timeout: True),
                             'session_done': done,
                             'private': Path('.'), 'prefix': Path('trial'), 'json': json,
                             'subprocess': subprocess}
                exec(compile(ast.Module(body=[loops[0]], type_ignores=[]), '<actual runner event loop>', 'exec'), namespace)  # noqa: S102 - trusted source loop with host-only I/O
                self.assertEqual(done.is_set(), expected)


if __name__ == '__main__':
    unittest.main()
