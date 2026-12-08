'use strict';
// A separate, owned HOST process. No Plex assets, authentication or playback.
if (!process.send) process.exit(125);
let started = false;
process.on('message', message => {
  const validId = message?.appId === '42' || (typeof message?.appId === 'string' && /^native_[a-z0-9_-]{1,32}$/.test(message.appId));
  if (message?.command === 'start' && !started && validId) {
    started = true;
    if (!message.suppressReady) process.send({event:'running', appId:message.appId, generation:message.generation});
  } else if (message?.command === 'exit' && started) process.exit(0);
});
process.on('disconnect', () => process.exit(0));
process.on('SIGTERM', () => process.exit(0));
