"""Local evidence validation for the finite navigation trial; no transport authority.

PNG/JPEG header checks are not an independent full decoder or content proof. The
capture helper decodes with ffmpeg; parent screenshot inspection remains required.
minDisplayedRevision is a lower bound, not exact pixel identity: clocks/artwork
may redraw while the native owner maintains the requested page/focus.
"""
import hashlib
import os
import re
import stat
import struct
from pathlib import Path


class NavigationCaptures:
    def __init__(self):
        self.local = []
        self.remote = []
        self.completion = None
        self.requested = []

    def capture(self, event, prefix, run):
        request = event.get('request')
        phase = 'dock' if len(self.requested) == 0 else 'apps'
        step, page, stage = (0, 0, 'capture-now') if phase == 'dock' else (4, 2, 'capture-after-key')
        fields = {'requestId', 'phase', 'generation', 'step', 'page', 'shortcut', 'index', 'minDisplayedRevision'}
        if len(self.requested) >= 2 or not isinstance(request, dict) or set(request) != fields:
            raise ValueError('unexpected capture request')
        if (event.get('stage') != stage or request['phase'] != phase or
                not re.fullmatch(r'[a-f0-9]{32}:' + phase, str(request['requestId'])) or
                any(type(request[k]) is not int for k in fields - {'requestId', 'phase'}) or
                (request['generation'], request['step'], request['page'], request['shortcut'], request['index']) != (1, step, page, 0, 0) or
                request['minDisplayedRevision'] < 1):
            raise ValueError('capture view/request mismatch')
        if phase == 'apps' and (len(self.remote) != 1 or
                request['requestId'].split(':')[0] != self.requested[0]['requestId'].split(':')[0] or
                request['minDisplayedRevision'] <= self.requested[0]['minDisplayedRevision']):
            raise ValueError('capture phase not acknowledged')
        self.requested.append(dict(request))
        prefix = Path(prefix)
        paths = {kind: Path(str(prefix) + suffix) for kind, suffix in [('png', '.png'), ('jpeg', '.jpg')]}
        if any(os.path.lexists(p) for p in paths.values()):
            raise ValueError('capture output already exists')
        # Caller supplies the existing fixed capture helper with its 20-second timeout.
        result = run(prefix)
        log = Path(str(prefix) + '.capture')
        with log.open('x') as file:
            os.chmod(log, 0o600)
            file.write(result.stdout + result.stderr)
        if result.returncode != 0:
            raise ValueError('capture subprocess failed')
        images = {kind: self._image(path, kind) for kind, path in paths.items()}
        receipt = {'request': dict(request), 'images': images}
        self.local.append(receipt)
        return {'type': 'capture-ack', 'ok': True, **receipt}

    @staticmethod
    def _image(path, kind):
        fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
        with os.fdopen(fd, 'rb') as file:
            before = os.fstat(file.fileno())
            maximum = 16 * 1024**2 if kind == 'png' else 18000
            if not stat.S_ISREG(before.st_mode) or before.st_nlink != 1 or not 0 < before.st_size <= maximum:
                raise ValueError('invalid capture image file')
            os.fchmod(file.fileno(), 0o600)
            body = file.read(maximum + 1)
            after = os.fstat(file.fileno())
            if len(body) != before.st_size or (before.st_size, before.st_mtime_ns) != (after.st_size, after.st_mtime_ns):
                raise ValueError('capture image changed during validation')
        image = {'bytes': len(body), 'sha256': hashlib.sha256(body).hexdigest()}
        if kind == 'png':
            if len(body) < 33 or body[:16] != b'\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR':
                raise ValueError('invalid PNG header')
            width, height = struct.unpack('>II', body[16:24])
            if (width, height) != (1920, 1080):
                raise ValueError('unexpected PNG dimensions')
            image.update(width=width, height=height)
        elif len(body) < 5 or not body.startswith(b'\xff\xd8\xff') or not body.endswith(b'\xff\xd9'):
            raise ValueError('invalid JPEG signature')
        return image

    def observe(self, event):
        if event.get('stage') == 'navigation-capture-accepted':
            receipt = {'request': event.get('request'), 'images': event.get('images')}
            index = len(self.remote)
            if self.completion is not None or index >= len(self.local) or index >= 2 or receipt != self.local[index]:
                raise ValueError('unexpected remote capture acknowledgment')
            self.remote.append(receipt)
        elif event.get('stage') == 'navigation-completed':
            if self.completion is not None or len(self.remote) != 2 or len(self.local) != 2 or event.get('captures') != self.remote:
                raise ValueError('navigation completion lacks two matched image receipts')
            self.completion = event['captures']

    def verified(self):
        return len(self.requested) == len(self.local) == len(self.remote) == 2 and self.completion == self.local == self.remote
