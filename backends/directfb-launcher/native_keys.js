/* Session-scoped SDK input routing. No Home-page hooks, global input grabs,
 * native Home activation, or persistent key-policy changes. Inactive by default. */
(function (root) {
  'use strict';
  function createNativeKeyRoute(key, send, options) {
    options = options || {};
    var clock = options.now || function () { return root.performance.now(); };
    if (!key || !key.KEYMAP || typeof send !== 'function') throw Error('Native key dispatcher required');
    var down = key.beforeKeydownDispatch, up = key.beforeKeyupDispatch;
    [down, up].forEach(function (dispatcher) {
      if (!dispatcher || typeof dispatcher.addEventListener !== 'function' || typeof dispatcher.removeEventListener !== 'function') throw Error('Unsupported native dispatcher');
    });
    var names = ['HOME', 'LAUNCHER', 'EXIT', 'UP', 'DOWN', 'LEFT', 'RIGHT', 'ENTER', 'BACKSPACE'];
    var byCode = {};
    names.forEach(function (name) {
      var code = key.KEYMAP[name];
      if (!Number.isSafeInteger(code) || code < 0 || byCode[code]) throw Error('Invalid native key map');
      byCode[code] = name;
    });
    var running = false, deadline = 0, revision = -1, mode = 'disabled', held = {};
    var lastTime = -Infinity;
    function fresh() {
      var time = clock();
      if (!Number.isFinite(time) || time < lastTime) { deadline = 0; mode = 'disabled'; return false; }
      lastTime = time;
      return running && mode !== 'disabled' && time < deadline;
    }
    function route(event, pressed) {
      if (!fresh()) { held = {}; return true; }
      var name = byCode[event.keyCode];
      if (!name) return true; // Power, volume, inputs and media keys remain native.
      var returning = name === 'HOME' || name === 'LAUNCHER' || name === 'EXIT';
      if (mode === 'native' && !returning && !held[event.keyCode]) return true;
      var previous = held[event.keyCode];
      if (!pressed && !previous) return true;
      if (pressed && (previous || event.repeat)) {
        // Consume only a repeat of a press that this route actually accepted.
        if (!previous) return true;
      } else {
        var message = returning ? {type:'return',key:name,down:pressed} : {type:'key',key:name,down:pressed};
        if (!pressed && previous) message = {type:previous.type,key:previous.key,down:false};
        try {
          if (send(message) !== true) { deadline = 0; mode = 'disabled'; held = {}; return true; }
        } catch { deadline = 0; mode = 'disabled'; held = {}; return true; }
        if (pressed) held[event.keyCode] = message;
        else delete held[event.keyCode];
      }
      // The SDK invokes its native sendResult callback even when a before-
      // dispatch listener returns false. Both UI dispatch and that native
      // callback must see the event as consumed.
      event.returnValue = false;
      event.stopPropagation();
      return false;
    }
    function onDown(event) { return route(event, true); }
    function onUp(event) { return route(event, false); }
    return {
      start:function () {
        if (running) return;
        down.addEventListener(onDown, true);
        try { up.addEventListener(onUp, true); }
        catch (error) { down.removeEventListener(onDown); throw error; }
        running = true;
      },
      lease:function (value) {
        if (!value || !Number.isSafeInteger(value.revision) || value.revision <= revision ||
            ['disabled','launcher','native'].indexOf(value.mode) < 0 ||
            !Number.isInteger(value.ttlMs) || value.ttlMs < 1 || value.ttlMs > 3000) throw Error('Invalid key-routing lease');
        var time = clock();
        if (!Number.isFinite(time) || time < lastTime) throw Error('Key-routing clock regressed');
        lastTime = time; revision = value.revision; mode = value.mode; deadline = time + value.ttlMs;
      },
      stop:function () {
        running = false; deadline = 0; mode = 'disabled'; held = {};
        try { down.removeEventListener(onDown); }
        finally { up.removeEventListener(onUp); }
      }
    };
  }
  if (typeof module === 'object' && module.exports) module.exports = {createNativeKeyRoute:createNativeKeyRoute};
  else root.createNativeKeyRoute = createNativeKeyRoute;
})(typeof window === 'object' ? window : globalThis);
