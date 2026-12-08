/* Deskbox native Home (variant "deskbox-home") for VIDAA operation-ui (Lane 3).
 *
 * Component factory consumed by native-entry.js through root.AlvidaaNativeComponent
 * (the factory carries variant = "deskbox-home").
 * Reuses the source-verified 75U8QTUK platform adapter for apps, inputs, launch
 * and settings. Fixed 1920x1080 design scaled to innerWidth with one transform.
 *
 * Engine limits (operation-ui, injected component):
 *   - no SVG markup, no canvas, no SDK icon fonts; star/heart/gear are divs;
 *   - inline styles only; geometric divs, borders and CSS gradients;
 *   - Cobalt quirks seen on the TV: box-sizing is ignored (sizes are content-box,
 *     borders added outside), right: is ignored on flex boxes, clip-path is ignored;
 *   - no backdrop blur: overlays are opaque;
 *   - transitions only on transform/opacity (150ms ease-out).
 *
 * Keys (verified in /opt/pkgs/tv.vidaa.app.ui/hisenseUI/static/js/sdk.js, module 4Ceh):
 *   the SDK's own window "keydown" capture listener runs first and dispatches the
 *   key synchronously: beforeKeydownDispatch listeners -> "key-down" on the focus
 *   element -> afterKeydownDispatch default handlers on document. Returning false
 *   from a beforeKeydownDispatch listener stops that whole dispatch, so the
 *   launcher consumes keys there and only for keys it handles. A later window
 *   capture listener could not stop the SDK; ours only logs and calls
 *   preventDefault on keys already consumed.
 *
 * Time: on this TV new Date() is already local; sdk.datetime.getLocalDate()
 * applies the offset a second time (17:34 -> 14:34, seen on screen), so the
 * clock uses new Date().
 *
 * 3-line key (MENU_SRC 409, TOOLS/SETTINGS 567): SystemUI's own MENU_SRC handler
 * (setting module tT4w, menuKeyHandler) returns early unless the current module
 * is live-tv/app-page/dlna/hi-media/miracast/air-play/pvr-media, so on the
 * launcher the key did nothing. The quick bar is the route
 * /setting/quickSetting?vk=T of the setting module; the launcher pushes it with
 * the absolute path from _V_SDK_.router.MODULE_ROUTE_MAP (vre Router class).
 * v6: the Launcher route meta gets coveredBy = /\/setting\/quickSetting$/ so the
 * SystemUI router renders the bar as a cover over the still-visible Home; the
 * first focus moves to the bar's first entry ("All settings") with the bar's VList.focus2(0)
 * (fallback: 3 Left key events). A backdrop div (first child of body, outside
 * the router views) shows the active wallpaper while a setting page sits over
 * the Home, instead of black.
 *
 * Model and language (read once per factory call, every lookup guarded):
 *   - device label: _V_SDK_.biz.hisfactory.getProductType(), the getter the
 *     stock launcher's own getModelName() wraps; "VIDAA TV" when it is missing
 *     or empty;
 *   - UI language: _V_SDK_.biz.language.getCurrentLanguageInfoState().value.code
 *     (ISO 639-2, e.g. "eng", "por"; the stock launcher reads the same state),
 *     then sdk.i18n / navigator.language; Portuguese -> pt-BR, anything else ->
 *     English (default).
 *
 * Layout:
 *   - top bar 72px: status + device (left), clock + date centered on the screen
 *   - upper zone: wallpaper (6 offline choices plus local images, deskbox.wallpaper;
 *     "Dynamic" tints with the focused item, debounced 120ms)
 *   - stage: 76px side margins, 1768px usable width shared by both rows;
 *     chevrons 32px from the screen edges, outside the cards
 *   - apps row: 11 visible 148x148 cards, gap 14 (1768px); the focused card
 *     grows with transform: scale(1.18) (origin bottom center), never with
 *     width; CSS chevrons when favorites are hidden left/right; icons inset 12px
 *   - dock row: 4 visible 427px cards, gap 20 (1768px) = inputs with signal, All Apps, Inputs,
 *     TV Settings, Wallpaper, Remote Keys; chevrons when cards
 *     are hidden left/right
 *   - custom wallpapers: .jpg/.jpeg/.png in /var/local/alvidaa/wallpapers/
 *     (listed with _V_SDK_.biz.file.getFilelist, read as base64 data URLs)
 *     plus deskbox.wallpaper.custom (URL or path)
 *   - library: opaque grid 6 columns, 5 visible rows; only the visible rows plus
 *     one margin row are rendered (keyed cells, clipped viewport)
 *   - keys modal: live keyCode capture and bindings saved in deskbox.keymap.custom
 *   - every top-level render node has a fixed key (v8): unkeyed, a dock card
 *     could reuse the rotated chevron element and spin in on focus
 *   - wallpaper picker: opaque bottom panel, live preview above, OK saves;
 *     thumbnails drawn at thumbnail size, cached image data released on close
 *
 * Storage: deskbox.* keys only (sdk.storage, launcher prefix).
 */
(function (root) {
  "use strict";

  var ACCENT = "#38BDF8";
  var GREEN = "#10B981";
  var GOLD = "#FACC15";
  var DEVICE_FALLBACK = "VIDAA TV";
  var ACTIONS = [
    { id: "toggle_favorite" }, { id: "open_library" }, { id: "open_inputs" },
    { id: "open_settings" }, { id: "open_quick" }
  ];
  // UI text: English is the default, pt-BR when the TV language is Portuguese.
  // {name} placeholders are filled by tr(). Dates use date_format.
  var STRINGS = {
    en: {
      weekdays: ["SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"],
      months: ["JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"],
      date_format: "{weekday}, {month} {day}",
      connected: "Connected", loading: "Loading apps…", no_apps: "No apps available",
      no_inputs: "No inputs available", signal: "Signal", current: "Current",
      all_apps: "All Apps", inputs_tile: "Inputs (HDMI / TV)", inputs_title: "Inputs",
      settings: "TV Settings", wallpaper: "Wallpaper", keys: "Remote Keys",
      act_toggle_favorite: "Pin/Unpin in Favorites", act_open_library: "Open All Apps",
      act_open_inputs: "Open Inputs (HDMI / TV)", act_open_settings: "Open TV Settings",
      act_open_quick: "Open Quick Bar (3-line key)", act_clear: "Clear all bindings",
      hint_open: "OK: Open", hint_switch: "OK: Switch", hint_close: "BACK: Close",
      hint_bind: "OK: Bind", hint_preview: "LEFT/RIGHT: Preview", hint_save: "OK: Save",
      hint_cancel: "BACK: Cancel",
      fav_key: "Key {key}: Pin to Favorites", fav_button: "Favorite button (above): Pin to Favorites",
      fav_add: "Favorite {name}", fav_remove: "Remove {name}",
      fav_added: "{name} pinned to Favorites", fav_removed: "{name} removed from Favorites",
      fav_need_focus: "Focus an app to pin it to Favorites",
      wp_saved: "Wallpaper: {name}", wp_hint: "Put .jpg/.png images in {dir} to use your own wallpaper",
      wp_unavailable: "Image unavailable", wp_local: "Local image", wp_custom: "Custom", wp_url: "Configured URL",
      wp_dynamic: "Dynamic", wp_dynamic_note: "Follows the focused app",
      wp_carbon: "Emerald Carbon", wp_carbon_note: "Dark green + graphite",
      wp_midnight: "Midnight Blue", wp_midnight_note: "Deep blue",
      wp_aurora: "Emerald Aurora", wp_aurora_note: "Green, cyan and violet",
      wp_crimson: "Deep Crimson", wp_crimson_note: "Dark red",
      wp_oled: "Pure OLED Black", wp_oled_note: "True black",
      keys_press_for: "Press the button for: {action}", keys_press_any: "Press any remote button to see its code",
      keys_no_name: "no KEYMAP name", keys_none: "no key yet", keys_cancel_hint: "BACK cancels the capture",
      keys_help: "OK on an action, then press the button to bind. The same key again unbinds it.",
      keys_cancelled: "Capture cancelled", keys_reserved: "Key {code} is reserved (arrows, OK, Back, Home, volume, power)",
      keys_cleared: "Bindings cleared", keys_unbound: "Key {code} unbound from {action}",
      keys_bound: "Key {code}{name} = {action}",
      quick_unavailable: "Quick bar unavailable: opening Settings",
      error: "Error: {message}", settings_error: "Could not open Settings", settings_error_detail: "Could not open Settings: {message}"
    },
    "pt-BR": {
      weekdays: ["DOM", "SEG", "TER", "QUA", "QUI", "SEX", "SÁB"],
      months: ["JAN", "FEV", "MAR", "ABR", "MAI", "JUN", "JUL", "AGO", "SET", "OUT", "NOV", "DEZ"],
      date_format: "{weekday}, {day} DE {month}",
      connected: "Conectado", loading: "Carregando apps…", no_apps: "Nenhum app disponível",
      no_inputs: "Nenhuma entrada disponível", signal: "Sinal ativo", current: "Atual",
      all_apps: "Todos os Apps", inputs_tile: "Entradas (HDMI / TV)", inputs_title: "Entradas",
      settings: "Ajustes da TV", wallpaper: "Plano de Fundo", keys: "Teclas do Controle",
      act_toggle_favorite: "Fixar/Remover nos Favoritos", act_open_library: "Abrir Todos os Apps",
      act_open_inputs: "Abrir Entradas (HDMI / TV)", act_open_settings: "Abrir Ajustes da TV",
      act_open_quick: "Abrir Barra Rápida (3 traços)", act_clear: "Apagar todos os vínculos",
      hint_open: "OK: Abrir", hint_switch: "OK: Trocar", hint_close: "VOLTAR: Fechar",
      hint_bind: "OK: Vincular", hint_preview: "ESQUERDA/DIREITA: Visualizar", hint_save: "OK: Salvar",
      hint_cancel: "VOLTAR: Cancelar",
      fav_key: "Tecla {key}: Fixar nos Favoritos", fav_button: "Botão Favoritar (acima): Fixar nos Favoritos",
      fav_add: "Favoritar {name}", fav_remove: "Remover {name}",
      fav_added: "{name} fixado nos Favoritos", fav_removed: "{name} removido dos Favoritos",
      fav_need_focus: "Foque um app para fixar nos Favoritos",
      wp_saved: "Plano de fundo: {name}", wp_hint: "Coloque imagens .jpg/.png em {dir} para usar seu próprio fundo",
      wp_unavailable: "Imagem indisponível", wp_local: "Imagem local", wp_custom: "Personalizado", wp_url: "URL configurada",
      wp_dynamic: "Dinâmico", wp_dynamic_note: "Muda com o app focado",
      wp_carbon: "Carbono Esmeralda", wp_carbon_note: "Verde escuro + grafite",
      wp_midnight: "Azul Meia-Noite", wp_midnight_note: "Azul profundo",
      wp_aurora: "Aurora Esmeralda", wp_aurora_note: "Verde, ciano e violeta",
      wp_crimson: "Carmesim Profundo", wp_crimson_note: "Vermelho escuro",
      wp_oled: "Preto OLED Puro", wp_oled_note: "Preto absoluto",
      keys_press_for: "Aperte o botão para: {action}", keys_press_any: "Aperte qualquer botão do controle para ver o código",
      keys_no_name: "sem nome no KEYMAP", keys_none: "nenhuma tecla ainda", keys_cancel_hint: "VOLTAR cancela a captura",
      keys_help: "OK numa ação e depois aperte o botão a vincular. Repetir a mesma tecla desvincula.",
      keys_cancelled: "Captura cancelada", keys_reserved: "Tecla {code} é reservada (setas, OK, Voltar, Home, volume, power)",
      keys_cleared: "Vínculos apagados", keys_unbound: "Tecla {code} desvinculada de {action}",
      keys_bound: "Tecla {code}{name} = {action}",
      quick_unavailable: "Barra rápida indisponível: abrindo Ajustes",
      error: "Falha: {message}", settings_error: "Falha ao abrir Ajustes", settings_error_detail: "Falha ao abrir Ajustes: {message}"
    }
  };
  // TV language code -> STRINGS key: Portuguese ("por", "pt", "pt-BR", "pt_BR") -> pt-BR,
  // anything else -> en. The first non-empty code found decides.
  function languageOf(code) {
    return /^(por|pt)([-_].*)?$/i.test(String(code).trim()) ? "pt-BR" : "en";
  }
  function detectLanguage(sdk) {
    var codes = [];
    try {
      var state = root._V_SDK_.biz.language.getCurrentLanguageInfoState();
      codes.push(state && state.value && state.value.code);
    } catch (_) {}
    try {
      var i18n = sdk.i18n;
      if (i18n && typeof i18n.getLanguage === "function") codes.push(i18n.getLanguage());
      if (i18n && typeof i18n.language === "string") codes.push(i18n.language);
    } catch (_) {}
    try { codes.push(root.navigator && root.navigator.language); } catch (_) {}
    for (var i = 0; i < codes.length; i++) {
      if (typeof codes[i] === "string" && codes[i].trim()) return languageOf(codes[i]);
    }
    return "en";
  }
  // Model shown in the top bar: the firmware product type (the stock launcher's
  // getModelName() returns biz.hisfactory.getProductType()), else "VIDAA TV".
  function detectDevice() {
    try {
      var name = root._V_SDK_.biz.hisfactory.getProductType();
      if (typeof name === "string" && name.trim()) return name.trim().slice(0, 40);
    } catch (_) {}
    return DEVICE_FALLBACK;
  }
  var LOG_SIZE = 15;
  var ICON_PAD = 12;
  // Stage: 76px side margins, 1768px usable width (76..1844) for both rows.
  // Home shelf: 11 visible cards, outer 148x148 for every card (fixed layout
  // width), gap 14 -> 11*148 + 10*14 = 1768px. The focused one grows with
  // transform: scale(FOCUS_SCALE) from the bottom center: 148 * 0.18 / 2 =
  // 13.3px per side, inside the 14px gap.
  var STAGE_LEFT = 76, STAGE_W = 1768;
  // Scroll chevrons: 16px box + 4px border, 32px from each screen edge.
  var ARROW_BOX = 20, ARROW_LEFT = 32, ARROW_RIGHT = 1920 - 32 - ARROW_BOX;
  var CARD = 148, CARD_BORDER = 3, GAP = 14, VISIBLE = 11, FOCUS_SCALE = 1.18;
  var SHELF_LEFT = STAGE_LEFT, SHELF_BASE = 876;
  // Dock: 4 visible wide cards across the same 1768px (outer 427, gap 20).
  var DOCK_VISIBLE = 4, DOCK_GAP = 20, DOCK_W = (STAGE_W - 3 * DOCK_GAP) / 4, DOCK_TOP = 896, DOCK_H = 136;
  // Custom wallpapers: images the user drops in /var/local/alvidaa/wallpapers/,
  // listed and read through the native file API (root PATH.VAR = /var).
  var WP_DIR = "/var/local/alvidaa/wallpapers/";
  var WP_DIR_REL = "local/alvidaa/wallpapers";
  // Left presses for the key fallback (focus2(0) is the main path).
  var QUICK_LEFT_STEPS = 3;
  var QUICK_COVER = /\/setting\/quickSetting$/;
  var PATH_VAR = 8, WP_MAX_CUSTOM = 12, WP_MAX_B64 = 12 * 1024 * 1024, WP_PANEL_VISIBLE = 6;
  // Dynamic tint follows the focus only after it rests this long.
  var TINT_DEBOUNCE = 120;
  // Library grid: 6 columns x 5 visible rows across the 1768px stage.
  var LIB_COLS = 6, LIB_ROWS = 5, LIB_CW = 258, LIB_CH = 160, LIB_GX = 44, LIB_GY = 16, LIB_TOP = 184;
  var LIB_MARGIN_DELAY = 250;
  // Storage keys.
  var KEY = {
    favorites: "deskbox.favorites", keymap: "deskbox.keymap.custom", wallpaper: "deskbox.wallpaper",
    wallpaperCustom: "deskbox.wallpaper.custom", keylog: "deskbox.keylog"
  };

  // Offline wallpapers: gradients plus optional tiny PNG tiles (no blur).
  var TEX = {
    carbon: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAgAAAAICAYAAADED76LAAAANklEQVR42mP4//8/FxYsBsRyQMzHAOUgYwwFcmgYQwEfGsZQgCKA7h5sClDchE0BipuwKUDBAGPjxAGpW+nfAAAAAElFTkSuQmCC",
    dots: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAABgAAAAYCAYAAADgdz34AAAAIklEQVR42mNgGAWjYBSMAuqC////S4Hw0LVgFIyCUTBSAQBEDgxdaqglKQAAAABJRU5ErkJggg==",
    diag: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAwAAAAMCAYAAABWdVznAAAAHklEQVR42mP4//8/HwgzEAtIUUyywURrGFU8+BQDAAhMSQlcK7k1AAAAAElFTkSuQmCC"
  };
  // Each wallpaper is a stack of single-gradient layers, bottom first: on the
  // TV only the first radial layer of a multi-gradient background rendered,
  // so every radial glow gets its own full-screen div.
  var WALLPAPERS = [
    { id: "dynamic", layers: [] },
    { id: "carbon", texture: TEX.carbon, texOpacity: 0.55, layers: [
      "linear-gradient(160deg,#161917 0%,#0e100f 52%,#070807 100%)",
      "radial-gradient(1300px 760px at 80% 6%, rgba(16,124,16,0.38), rgba(0,0,0,0) 62%)",
      "radial-gradient(1000px 640px at 6% 96%, rgba(16,124,16,0.18), rgba(0,0,0,0) 70%)"] },
    { id: "midnight", texture: TEX.dots, texOpacity: 0.8, layers: [
      "linear-gradient(180deg,#0b1834 0%,#081127 46%,#040815 100%)",
      "radial-gradient(1500px 820px at 72% -6%, rgba(37,99,235,0.52), rgba(0,0,0,0) 62%)",
      "radial-gradient(1100px 700px at 0% 104%, rgba(14,165,233,0.26), rgba(0,0,0,0) 66%)"] },
    { id: "aurora", layers: [
      "linear-gradient(180deg,#05150f 0%,#061b17 42%,#030807 100%)",
      "radial-gradient(1300px 520px at 28% 8%, rgba(16,185,129,0.46), rgba(0,0,0,0) 66%)",
      "radial-gradient(1100px 520px at 76% 20%, rgba(56,189,248,0.30), rgba(0,0,0,0) 64%)",
      "radial-gradient(900px 420px at 54% 2%, rgba(168,85,247,0.26), rgba(0,0,0,0) 62%)"] },
    { id: "crimson", texture: TEX.diag, texOpacity: 0.7, layers: [
      "linear-gradient(160deg,#1b0607 0%,#12040a 52%,#070203 100%)",
      "radial-gradient(1300px 740px at 74% 10%, rgba(220,38,38,0.40), rgba(0,0,0,0) 62%)",
      "radial-gradient(1000px 640px at 6% 94%, rgba(127,29,29,0.42), rgba(0,0,0,0) 68%)"] },
    { id: "oled", layers: ["#000000"] }
  ];
  function indexIn(list, id) {
    for (var i = 0; i < list.length; i++) if (list[i].id === id) return i;
    return -1;
  }
  function wallpaperById(id) { return indexIn(WALLPAPERS, id); }
  function isCustomId(id) { return typeof id === "string" && /^(file|custom):./.test(id); }
  function mimeOf(name) { return /\.png$/i.test(name) ? "image/png" : "image/jpeg"; }
  function baseName(path) { return String(path).split("/").pop(); }
  // getFilelist returns a string; accept JSON arrays and common separators.
  function parseFileList(raw) {
    var names = [];
    if (Array.isArray(raw)) names = raw;
    else if (typeof raw === "string" && raw) {
      var text = raw.trim();
      if (text.charAt(0) === "[") { try { names = JSON.parse(text); } catch (_) { names = []; } }
      else names = text.split(/[\r\n,;|\t]+/);
    }
    var seen = {};
    return names.map(function (n) { return String(n).trim(); }).filter(function (n) {
      if (!/^[^\/\\]+\.(jpe?g|png)$/i.test(n) || seen[n]) return false;
      seen[n] = true;
      return true;
    }).sort();
  }

  var TINTS = [
    "radial-gradient(1100px 640px at 26% 18%, rgba(56,189,248,0.20), rgba(0,0,0,0) 62%), linear-gradient(158deg,#070c12 0%,#0b141d 54%,#05080b 100%)",
    "radial-gradient(1100px 640px at 68% 14%, rgba(16,185,129,0.18), rgba(0,0,0,0) 60%), linear-gradient(158deg,#06100d 0%,#0a1714 54%,#05080b 100%)",
    "radial-gradient(1100px 640px at 44% 20%, rgba(139,92,246,0.19), rgba(0,0,0,0) 62%), linear-gradient(158deg,#0b0812 0%,#120e1b 54%,#05080b 100%)",
    "radial-gradient(1100px 640px at 72% 18%, rgba(245,158,11,0.16), rgba(0,0,0,0) 60%), linear-gradient(158deg,#100c06 0%,#17120a 54%,#05080b 100%)",
    "radial-gradient(1100px 640px at 32% 14%, rgba(236,72,153,0.16), rgba(0,0,0,0) 60%), linear-gradient(158deg,#110810 0%,#180c14 54%,#05080b 100%)",
    "radial-gradient(1100px 640px at 58% 22%, rgba(20,184,166,0.18), rgba(0,0,0,0) 62%), linear-gradient(158deg,#061110 0%,#0a1717 54%,#05080b 100%)",
    "radial-gradient(1100px 640px at 20% 16%, rgba(99,102,241,0.20), rgba(0,0,0,0) 62%), linear-gradient(158deg,#080a14 0%,#0d1020 54%,#05080b 100%)",
    "radial-gradient(1100px 640px at 62% 12%, rgba(248,113,113,0.15), rgba(0,0,0,0) 60%), linear-gradient(158deg,#100808 0%,#180d0d 54%,#05080b 100%)"
  ];

  function px(n) { return n + "px"; }
  // Copy of a layer style with every px length scaled (gradient radii).
  function scaleLayer(layer, f) {
    var out = {};
    Object.keys(layer).forEach(function (prop) {
      var value = layer[prop];
      out[prop] = typeof value === "string" && prop !== "backgroundImage"
        ? value.replace(/(\d+(?:\.\d+)?)px/g, function (_, n) { return Math.round(Number(n) * f * 10) / 10 + "px"; })
        : value;
    });
    return out;
  }

  function hash(text) {
    var value = 0, i;
    for (i = 0; i < text.length; i++) value = (value * 31 + text.charCodeAt(i)) % 100003;
    return value;
  }

  function assign(target, more) {
    Object.keys(more || {}).forEach(function (key) { target[key] = more[key]; });
    return target;
  }

  function two(n) { return ("0" + n).slice(-2); }

  var factory = root.AlvidaaNativeComponent = function (sdk) {
    var LANG = detectLanguage(sdk);
    var TEXT = STRINGS[LANG];
    var DEVICE = detectDevice();
    function tr(id, vars) {
      var value = TEXT[id] != null ? TEXT[id] : STRINGS.en[id];
      return String(value == null ? id : value).replace(/\{(\w+)\}/g, function (all, name) {
        return vars && vars[name] != null ? String(vars[name]) : all;
      });
    }
    function actionLabel(id) { return tr("act_" + id); }
    function wpLabel(wp) { return wp.label || tr("wp_" + wp.id); }
    function wpNote(wp) { return wp.note || tr("wp_" + wp.id + "_note"); }
    var keys = sdk.key.KEYMAP || {};
    function k(name, fallback) { return typeof keys[name] === "number" ? keys[name] : fallback; }
    var K = {
      LEFT: k("LEFT", 37), UP: k("UP", 38), RIGHT: k("RIGHT", 39), DOWN: k("DOWN", 40),
      ENTER: k("ENTER", 13), BACK: k("BACKSPACE", 8), EXIT: k("EXIT", 27)
    };
    // Never bindable: navigation, Back/Exit, Home and the keys the user must keep.
    var RESERVED = [K.LEFT, K.UP, K.RIGHT, K.DOWN, K.ENTER, K.BACK, K.EXIT,
      k("HOME", 36), k("LAUNCHER", 547), k("POWER", 400), k("VOLUME_UP", 411),
      k("VOLUME_DOWN", 412), k("MUTE", 413)];
    // 3-line key (MENU_SRC 409, TOOLS/SETTINGS 567): the launcher opens the
    // native quick-settings bar itself (the system handler skips the launcher),
    // unless the user remapped the code in deskbox.keymap.custom.
    var QUICK_KEYS = [k("MENU_SRC", 409), k("TOOLS", 567), k("SETTINGS", 567)];
    // Still reach the system while the keys modal is open.
    var MODAL_PASS = [k("HOME", 36), k("LAUNCHER", 547), k("POWER", 400),
      k("VOLUME_UP", 411), k("VOLUME_DOWN", 412), k("MUTE", 413)];

    var codeNames = {};
    Object.keys(keys).forEach(function (name) {
      var code = keys[name];
      if (typeof code !== "number") return;
      var list = codeNames[code] || (codeNames[code] = []);
      if (list.length < 2) list.push(name);
    });
    function keyName(code) {
      var list = codeNames[code];
      return list ? list.join("/") : "";
    }

    function appId(app) { return String(app.appId); }
    function iconOf(app) {
      var candidates = [app.img, app.presetImg, app.icon, app.appIcon, app.httpIcon,
        app.icon_web_url, app.icon_local_url];
      for (var i = 0; i < candidates.length; i++) {
        var value = candidates[i];
        if (typeof value === "string" && /^(var\/local\/storeAppIcon\/|file:\/\/\/|https?:\/\/img\.vidaahub\.com\/|\/(?!\/)|data:image\/(png|jpeg|webp);base64,)/i.test(value)) {
          return value.indexOf("var/local/storeAppIcon/") === 0 ? "file:///hisenseUI/" + value : value;
        }
      }
      return "";
    }
    function remember(key, value) {
      try { sdk.storage.set(key, value); } catch (_) {}
    }
    function recall(key) {
      try {
        var value = sdk.storage.get(key);
        if (typeof value === "string" && value) value = JSON.parse(value);
        return value;
      } catch (_) { return null; }
    }
    function stored(key) {
      try { var value = sdk.storage.get(key); return value === undefined || value === "" ? null : value; }
      catch (_) { return null; }
    }
    function parsed(value) {
      if (typeof value === "string" && /^\s*[\[{"]/.test(value)) { try { return JSON.parse(value); } catch (_) { return value; } }
      return value;
    }

    return {
      name: "Launcher",
      data: function () {
        var saved = parsed(stored(KEY.favorites));
        var custom = parsed(stored(KEY.keymap));
        var map = {};
        if (custom && typeof custom === "object") {
          Object.keys(custom).forEach(function (code) {
            var n = Number(code);
            if (isFinite(n) && RESERVED.indexOf(n) < 0 &&
                ACTIONS.some(function (a) { return a.id === custom[code]; })) map[String(n)] = custom[code];
          });
        }
        var wallpaper = "dynamic";
        try {
          var savedWp = stored(KEY.wallpaper);
          if (typeof savedWp === "string" && (wallpaperById(savedWp) >= 0 || isCustomId(savedWp))) wallpaper = savedWp;
        } catch (_) {}
        return {
          apps: [], sources: [], now: new Date(), width: root.innerWidth || 1920,
          zone: "apps", appIndex: 0, inputIndex: 0, shelfStart: 0, tintKey: "", libMargin: false,
          wallpaper: wallpaper, wpIndex: Math.max(0, wallpaperById(wallpaper)), customWps: [],
          overlay: "", libIndex: 0, libFocus: "grid", pickIndex: 0,
          keysIndex: 0, capturing: "", lastKey: null, keysMsg: "",
          loading: true, error: "", toast: "",
          favorites: Array.isArray(saved) ? saved.map(String) : [],
          favRev: 0, customKeys: map
        };
      },
      mounted: function () { this.start(); },
      activated: function () { this.start(); },
      deactivated: function () { this.stop(); },
      beforeDestroy: function () { this.stop(); },
      methods: {
        start: function () {
          if (this._running) return;
          this._running = true;
          var vm = this;
          this._platform = root.AlvidaaNativePlatform(sdk, function (data) {
            vm.apps = data.apps.filter(function (app) {
              return app && app.appId != null && typeof app.appName === "string" &&
                app.appName.trim() && appId(app) !== "vidaa-home" && appId(app) !== "206";
            });
            vm.sources = data.sources.filter(function (input) {
              return input && input.sourceId != null && !input.hotelLocked;
            });
            vm.loading = data.waiting;
            vm.error = data.errors.join("; ");
            vm.clamp();
          });
          this._platform.start();
          this._clock = setInterval(function () {
            var next = new Date();
            if (next.getMinutes() !== vm.now.getMinutes() || next.getHours() !== vm.now.getHours() ||
                next.getDate() !== vm.now.getDate()) vm.now = next;
          }, 1000);
          this._resize = function () { vm.width = root.innerWidth || 1920; };
          if (root.addEventListener) root.addEventListener("resize", this._resize);
          this.bindKeys();
          this.loadCustomWallpapers();
          this.watchRoutes();
          root.AlvidaaNativeActive = this;
        },
        stop: function () {
          this._running = false;
          if (this._platform) this._platform.stop();
          clearInterval(this._clock);
          clearTimeout(this._toastTimer);
          clearTimeout(this._logTimer);
          clearTimeout(this._tintTimer);
          clearTimeout(this._libTimer);
          this.unbindKeys();
          if (root.removeEventListener) root.removeEventListener("resize", this._resize);
          if (root.AlvidaaNativeActive === this) root.AlvidaaNativeActive = null;
        },

        // keys ------------------------------------------------------------------
        onLauncher: function () {
          try { return this._running && sdk.router.isCurrentPathEqualTo("/Launcher"); }
          catch (_) { return false; }
        },
        bindKeys: function () {
          var vm = this;
          var before = sdk.key.beforeKeydownDispatch;
          var beforeUp = sdk.key.beforeKeyupDispatch;
          this._down = {};
          // Official SDK hook: returning false stops the dispatch of that key only.
          this._hookDown = function (event) {
            if (!vm.onLauncher()) return true;
            if (vm.handleKey(event.keyCode, !!event.repeat)) {
              vm._down[event.keyCode] = true;
              vm._consumed = { code: event.keyCode, at: Date.now() };
              return false;
            }
            return true;
          };
          this._hookUp = function (event) {
            if (vm._down[event.keyCode]) { delete vm._down[event.keyCode]; return false; }
            return true;
          };
          if (before && typeof before.addEventListener === "function") {
            before.addEventListener(this._hookDown);
            if (beforeUp && typeof beforeUp.addEventListener === "function") beforeUp.addEventListener(this._hookUp);
            this._hooked = true;
          } else if (root.document && root.document.body) {
            // Fallback for SDKs without the hook: stop key-down before the default handlers.
            this._bodyDown = function (event) {
              if (vm.onLauncher() && vm.handleKey(event.keyCode, !!event.repeat)) event.stopPropagation();
            };
            root.document.body.addEventListener("key-down", this._bodyDown);
          }
          // Window capture listener: diagnostics log for every key, and
          // preventDefault/stopImmediatePropagation only for keys consumed above.
          this._domDown = function (event) {
            if (!vm._running) return;
            vm.logKey(event);
            var c = vm._consumed;
            if (c && c.code === event.keyCode && Date.now() - c.at < 200) {
              vm._consumed = null;
              if (event.preventDefault) event.preventDefault();
              if (event.stopImmediatePropagation) event.stopImmediatePropagation();
            }
          };
          if (root.addEventListener) root.addEventListener("keydown", this._domDown, true);
        },
        unbindKeys: function () {
          var before = sdk.key.beforeKeydownDispatch, beforeUp = sdk.key.beforeKeyupDispatch;
          if (this._hooked) {
            if (before) before.removeEventListener(this._hookDown);
            if (beforeUp && beforeUp.removeEventListener) beforeUp.removeEventListener(this._hookUp);
            this._hooked = false;
          }
          if (this._bodyDown && root.document && root.document.body) {
            root.document.body.removeEventListener("key-down", this._bodyDown);
            this._bodyDown = null;
          }
          if (root.removeEventListener && this._domDown) root.removeEventListener("keydown", this._domDown, true);
        },
        logKey: function (event) {
          var vm = this;
          var log = this._keyLog || (this._keyLog = recall(KEY.keylog) || []);
          if (!Array.isArray(log)) log = this._keyLog = [];
          log.push({ t: Date.now(), keyCode: event.keyCode, code: event.code || "",
            name: keyName(event.keyCode) });
          while (log.length > LOG_SIZE) log.shift();
          if (!this._logTimer) {
            this._logTimer = setTimeout(function () {
              vm._logTimer = null;
              remember(KEY.keylog, JSON.stringify(vm._keyLog));
            }, 400);
          }
        },

        handleKey: function (code, repeat) {
          this.lastKey = { code: code, name: keyName(code), at: Date.now() };
          if (this.overlay === "keys") return this.keysModalKey(code, repeat);

          var action = this.customKeys[String(code)];
          if (action && RESERVED.indexOf(code) < 0) {
            if (!repeat) this.runAction(action);
            return true;
          }
          if (QUICK_KEYS.indexOf(code) >= 0) {
            if (!repeat) {
              if (this.overlay) this.closeOverlay();
              this.openQuick();
            }
            return true;
          }
          if (code === K.ENTER) {
            if (!repeat) this.activate();
            return true;
          }
          if (code === K.BACK || code === K.EXIT) {
            if (!this.overlay) return false;
            if (!repeat) {
              if (this.overlay === "library" && this.libFocus === "fav") this.libFocus = "grid";
              else this.closeOverlay();
            }
            return true;
          }
          if ([K.LEFT, K.RIGHT, K.UP, K.DOWN].indexOf(code) < 0) return false;
          this.navigate(code);
          return true;
        },
        navigate: function (code) {
          if (this.overlay === "library") {
            var cols = 6, count = this.apps.length;
            if (this.libFocus === "fav") {
              if (code === K.DOWN) this.libFocus = "grid";
              return;
            }
            if (code === K.UP && this.libIndex < cols) { this.libFocus = "fav"; return; }
            if (code === K.LEFT) this.libIndex--;
            else if (code === K.RIGHT) this.libIndex++;
            else if (code === K.UP) this.libIndex -= cols;
            else if (code === K.DOWN) this.libIndex = Math.min(this.libIndex + cols, Math.max(0, count - 1));
            this.libIndex = Math.max(0, Math.min(this.libIndex, Math.max(0, count - 1)));
            return;
          }
          if (this.overlay === "inputs") {
            if (code === K.UP) this.pickIndex--;
            else if (code === K.DOWN) this.pickIndex++;
            this.clamp();
            return;
          }
          if (this.overlay === "wallpaper") {
            // Live preview: the wallpaper behind the panel follows the focus.
            if (code === K.LEFT) this.wpIndex = Math.max(0, this.wpIndex - 1);
            else if (code === K.RIGHT) this.wpIndex = Math.min(this.allWallpapers().length - 1, this.wpIndex + 1);
            return;
          }
          if (this.zone === "apps") {
            if (code === K.LEFT) this.appIndex--;
            else if (code === K.RIGHT) this.appIndex++;
            else if (code === K.DOWN) { this.zone = "inputs"; this.inputIndex = 0; }
          } else {
            if (code === K.LEFT) this.inputIndex--;
            else if (code === K.RIGHT) this.inputIndex++;
            else if (code === K.UP) this.zone = "apps";
          }
          this.clamp();
        },
        keysModalKey: function (code, repeat) {
          if (MODAL_PASS.indexOf(code) >= 0) return false;
          // Shown live and the quick-settings bar still opens (bindable in capture).
          if (!this.capturing && QUICK_KEYS.indexOf(code) >= 0 && !this.customKeys[String(code)]) {
            if (!repeat) this.openQuick();
            return true;
          }
          if (repeat && code !== K.UP && code !== K.DOWN) return true;
          if (this.capturing) {
            if (code === K.BACK || code === K.EXIT) { this.capturing = ""; this.keysMsg = tr("keys_cancelled"); return true; }
            if (RESERVED.indexOf(code) >= 0) {
              this.keysMsg = tr("keys_reserved", { code: code });
              return true;
            }
            this.bindKey(code, this.capturing);
            this.capturing = "";
            return true;
          }
          if (code === K.UP) { this.keysIndex = Math.max(0, this.keysIndex - 1); return true; }
          if (code === K.DOWN) { this.keysIndex = Math.min(ACTIONS.length, this.keysIndex + 1); return true; }
          if (code === K.ENTER) {
            if (this.keysIndex === ACTIONS.length) {
              this.setCustom({});
              this.keysMsg = tr("keys_cleared");
            } else {
              this.capturing = ACTIONS[this.keysIndex].id;
              this.keysMsg = "";
            }
            return true;
          }
          if (code === K.BACK || code === K.EXIT) { this.closeOverlay(); return true; }
          return true; // any other key: shown live, not passed to the system
        },
        bindKey: function (code, action) {
          var map = assign({}, this.customKeys);
          var key = String(code);
          var label = actionLabel(action);
          if (map[key] === action) {
            delete map[key];
            this.keysMsg = tr("keys_unbound", { code: code, action: label });
          } else {
            map[key] = action;
            this.keysMsg = tr("keys_bound", { code: code, name: keyName(code) ? " (" + keyName(code) + ")" : "", action: label });
          }
          this.setCustom(map);
        },
        setCustom: function (map) {
          this.customKeys = map;
          remember(KEY.keymap, JSON.stringify(map));
        },
        boundTo: function (action) {
          var map = this.customKeys;
          return Object.keys(map).filter(function (code) { return map[code] === action; }).map(Number);
        },
        runAction: function (action) {
          if (action === "toggle_favorite") {
            var target = this.focusedApp();
            if (target) this.toggleFavorite(target);
            else this.say(tr("fav_need_focus"));
            return;
          }
          if (this.overlay) this.closeOverlay();
          if (action === "open_library") this.openLibrary();
          else if (action === "open_inputs") this.openPicker();
          else if (action === "open_settings") this.openSettings();
          else if (action === "open_quick") this.openQuick();
        },

        // data ----------------------------------------------------------------
        shelf: function () {
          var vm = this;
          var ids = this.favorites;
          if (!ids.length) return this.apps.slice(0, VISIBLE);
          var list = ids.map(function (key) {
            return vm.apps.filter(function (app) { return appId(app) === key; })[0];
          }).filter(Boolean);
          return list.length ? list : this.apps.slice(0, VISIBLE);
        },
        // The window only scrolls when the focus would reach its first/last
        // slot, so most moves are a pure transform on two fixed-size cards.
        appWindowStart: function () {
          var count = this.shelf().length;
          var start = Math.max(0, Math.min(this.shelfStart, Math.max(0, count - VISIBLE)));
          if (this.appIndex < start + 1) start = this.appIndex - 1;
          else if (this.appIndex > start + VISIBLE - 2) start = this.appIndex - VISIBLE + 2;
          return Math.max(0, Math.min(start, Math.max(0, count - VISIBLE)));
        },
        isFavorite: function (app) {
          return !!app && this.favorites.indexOf(appId(app)) >= 0;
        },
        toggleFavorite: function (app) {
          if (!app) return;
          var key = appId(app);
          var ids = (this.favorites.length ? this.favorites : this.apps.slice(0, VISIBLE).map(appId)).slice();
          var at = ids.indexOf(key);
          if (at >= 0) ids.splice(at, 1); else ids.push(key);
          this.favorites = ids;            // new array: reactive for shelf and grid
          this.favRev = this.favRev + 1;   // render dependency, forces the star refresh
          remember(KEY.favorites, ids.slice());
          this.say(tr(at >= 0 ? "fav_removed" : "fav_added", { name: app.appName }));
          this.clamp();
        },
        focusedApp: function () {
          if (this.overlay === "library") return this.apps[this.libIndex] || null;
          if (this.overlay === "" && this.zone === "apps") return this.shelf()[this.appIndex] || null;
          return null;
        },
        say: function (text) {
          var vm = this;
          this.toast = text;
          clearTimeout(this._toastTimer);
          this._toastTimer = setTimeout(function () { vm.toast = ""; }, 1800);
        },
        sourceName: function (input) {
          var label = input.rename || input.deviceName || input.displayname2 ||
            input.displayName || input.name || String(input.sourceId);
          if (/^[A-Z]{2,4}[0-9]{4,}$/.test(label) && sdk.i18n && sdk.i18n.t) {
            try {
              var translated = sdk.i18n.t(label);
              if (translated && translated !== label) return input.name || label;
            } catch (_) { return input.name || label; }
          }
          return label;
        },
        portName: function (input) {
          var id = String(input.sourceId);
          var m = /^HDMI\s*([0-9])$/i.exec(id);
          if (m) return "HDMI " + m[1];
          if (id === "TV" || id === "284") return "TV";
          return input.name || id;
        },
        signalOf: function (input) {
          if (!input) return false;
          var fields = ["hasSignal", "isSignal", "has_signal", "is_signal", "signal", "connected"];
          for (var i = 0; i < fields.length; i++) {
            var value = input[fields[i]];
            if (value === true || value === 1 || value === "1" || value === "true") return true;
          }
          return input.signalValue === 1 || input.signalValue === 2;
        },
        isTuner: function (input) {
          var id = String(input.sourceId);
          return id === "TV" || id === "284" || /^(D|A)?TV$/i.test(id);
        },
        // Physical ports only: AirPlay / Screen Sharing etc. also report a signal.
        isPhysical: function (input) {
          if (input.sourceType === "physicalInput") return true;
          var text = String(input.sourceId) + " " + (input.name || "");
          return /\b(HDMI\s*[0-9]|AVS?|CVBS|COMPONENT|YPBPR|SCART|VGA)\b/i.test(text);
        },
        ports: function () {
          var vm = this;
          var list = this.sources.filter(function (input) {
            return vm.isTuner(input) || vm.isPhysical(input);
          });
          return list.length ? list : this.sources;
        },
        activeInputs: function () {
          var vm = this;
          return this.sources.filter(function (input) {
            return !vm.isTuner(input) && vm.isPhysical(input) && vm.signalOf(input);
          });
        },
        dockItems: function () {
          var items = this.activeInputs().slice(0, 3).map(function (input) {
            return { type: "input", source: input };
          });
          return items.concat([{ type: "library" }, { type: "picker" }, { type: "settings" },
            { type: "wallpaper" }, { type: "keys" }]);
        },
        dockWindowStart: function () {
          var count = this.dockItems().length;
          return Math.max(0, Math.min(this.inputIndex - (DOCK_VISIBLE - 1), Math.max(0, count - DOCK_VISIBLE)));
        },
        // Wallpaper shown now: the previewed one while the picker is open.
        allWallpapers: function () { return WALLPAPERS.concat(this.customWps); },
        savedWallpaperIndex: function () { return indexIn(this.allWallpapers(), this.wallpaper); },
        currentWallpaper: function () {
          var all = this.allWallpapers();
          var index = this.overlay === "wallpaper" ? this.wpIndex : this.savedWallpaperIndex();
          return all[index] || WALLPAPERS[0];
        },
        wpWindowStart: function () {
          var count = this.allWallpapers().length;
          return Math.max(0, Math.min(this.wpIndex - (WP_PANEL_VISIBLE - 1), Math.max(0, count - WP_PANEL_VISIBLE)));
        },
        fileApi: function () {
          var biz = root._V_SDK_ && root._V_SDK_.biz;
          return biz && biz.file ? biz.file : null;
        },
        // Images in /var/local/alvidaa/wallpapers/ (listed natively) plus the
        // optional deskbox.wallpaper.custom value: a path, a list of paths or an
        // http(s)/data URL. Only names; image data is read when first shown.
        loadCustomWallpapers: function () {
          var F = this.fileApi(), list = [], seen = {};
          function add(entry) {
            if (list.length >= WP_MAX_CUSTOM || seen[entry.id]) return;
            seen[entry.id] = true;
            list.push(entry);
          }
          if (F && typeof F.getFilelist === "function") {
            var raw = null;
            try { raw = F.getFilelist(WP_DIR_REL, PATH_VAR); } catch (_) { raw = null; }
            parseFileList(raw).forEach(function (name) {
              add({ id: "file:" + name, label: name.replace(/\.[^.]+$/, ""), note: tr("wp_local"),
                image: true, rel: WP_DIR_REL + "/" + name, mime: mimeOf(name) });
            });
          }
          var custom = parsed(stored(KEY.wallpaperCustom));
          (Array.isArray(custom) ? custom : (typeof custom === "string" && custom ? [custom] : []))
            .forEach(function (value) {
              value = String(value).trim();
              if (/^(https?:\/\/|data:image\/)/i.test(value)) {
                add({ id: "custom:" + value.slice(0, 200), label: tr("wp_custom"), note: tr("wp_url"),
                  image: true, url: value });
              } else if (/\.(jpe?g|png)$/i.test(value) && value.indexOf("..") < 0) {
                var rel = value.indexOf("/var/") === 0 ? value.slice(5) : (value.charAt(0) === "/" ? "" : value);
                if (rel) add({ id: "custom:" + value, label: baseName(value).replace(/\.[^.]+$/, ""),
                  note: KEY.wallpaperCustom, image: true, rel: rel, mime: mimeOf(value) });
              }
            });
          this.customWps = list;
          if (this.overlay !== "wallpaper") this.wpIndex = Math.max(0, this.savedWallpaperIndex());
        },
        // CSS url() for an image wallpaper, read once with readWithBase64 and cached.
        imageUrl: function (wp) {
          var cache = this._wpCache || (this._wpCache = {});
          if (cache[wp.id] !== undefined) return cache[wp.id];
          var src = "";
          if (wp.url) src = wp.url;
          else {
            var F = this.fileApi();
            try {
              var b64 = F && typeof F.readWithBase64 === "function" ? F.readWithBase64(wp.rel, PATH_VAR) : "";
              if (typeof b64 === "string" && b64.length > 64 && b64.length < WP_MAX_B64) src = "data:" + wp.mime + ";base64," + b64;
            } catch (_) { src = ""; }
          }
          cache[wp.id] = src ? "url(" + JSON.stringify(src) + ")" : "";
          return cache[wp.id];
        },
        backgroundLayers: function (wp) {
          wp = wp || this.currentWallpaper();
          if (wp.image) {
            var url = this.imageUrl(wp);
            if (url) return [{ backgroundColor: "#000000" }, { backgroundImage: url, backgroundSize: "cover",
              backgroundPosition: "center", backgroundRepeat: "no-repeat" }];
            wp = WALLPAPERS[0]; // unreadable image: fall back to Dynamic
          }
          if (wp.id !== "dynamic") return wp.layers.map(function (layer) { return { background: layer }; });
          // TINTS are "radial, linear": split them, linear base first.
          var t = this.tint(), cut = t.indexOf(", linear-gradient(");
          return (cut > 0 ? [t.slice(cut + 2), t.slice(0, cut)] : [t]).map(function (layer) { return { background: layer }; });
        },
        // Dynamic tint: keyed by the focused Home item, applied only after
        // the focus rests TINT_DEBOUNCE ms, so holding an arrow does not
        // repaint the full-screen gradient on every step.
        tintSource: function () {
          var key = DEVICE;
          if (this.zone === "apps") {
            var app = this.shelf()[this.appIndex];
            if (app) key = app.appName;
          } else {
            var item = this.dockItems()[this.inputIndex];
            if (item) key = item.source ? this.sourceName(item.source) : item.type;
          }
          return key;
        },
        scheduleTint: function () {
          var vm = this;
          clearTimeout(this._tintTimer);
          this._tintTimer = setTimeout(function () {
            vm._tintTimer = null;
            var key = vm.tintSource();
            if (key !== vm.tintKey) vm.tintKey = key;
          }, TINT_DEBOUNCE);
        },
        tint: function () {
          var key = this.overlay === "wallpaper" ? DEVICE : (this.tintKey || DEVICE);
          return TINTS[hash(key) % TINTS.length];
        },
        clamp: function () {
          var apps = this.shelf().length;
          this.appIndex = Math.max(0, Math.min(this.appIndex, Math.max(0, apps - 1)));
          this.shelfStart = this.appWindowStart();
          this.inputIndex = Math.max(0, Math.min(this.inputIndex, this.dockItems().length - 1));
          this.libIndex = Math.max(0, Math.min(this.libIndex, Math.max(0, this.apps.length - 1)));
          this.pickIndex = Math.max(0, Math.min(this.pickIndex, Math.max(0, this.ports().length - 1)));
          this.scheduleTint();
        },
        clockText: function () {
          var d = this.now;
          return two(d.getHours()) + ":" + two(d.getMinutes());
        },
        dateText: function () {
          var d = this.now;
          return tr("date_format", { weekday: TEXT.weekdays[d.getDay()], day: d.getDate(), month: TEXT.months[d.getMonth()] });
        },

        // actions ---------------------------------------------------------------
        run: function (action) {
          var vm = this;
          try {
            var result = action();
            if (result && typeof result.then === "function") {
              result.catch(function (error) { vm.error = tr("error", { message: error && error.message || error }); });
            }
          } catch (error) { this.error = tr("error", { message: error.message }); }
        },
        openSettings: function () {
          // Stock 43Q6QV launcher: me.req("setting").open("settings"). The MAINMENU
          // form is the stock submenu variant; it is only a fallback.
          var vm = this;
          function fallback(first) {
            try {
              var cm = sdk.apc && sdk.apc.CMDMETHOD;
              var second = sdk.me.req("setting").open("settings",
                { from: cm && cm.MAINMENU, vk: "T" });
              if (second && typeof second.then === "function") {
                second.catch(function () { vm.error = tr("settings_error"); });
              }
            } catch (error) { vm.error = tr("settings_error_detail", { message: first && first.message || error.message }); }
          }
          try {
            var result = sdk.me.req("setting").open("settings");
            if (result && typeof result.then === "function") result.catch(fallback);
          } catch (error) { fallback(error); }
        },
        // Native quick-settings bar (the 3-line key outside the launcher).
        // SystemUI pushes "/setting/quickSetting?vk=T" from the setting module;
        // module routes live under "/<MODULE_ROUTE_MAP.setting>/...".
        //
        // Overlay: the SystemUI router (sdk.js beforeResolve) turns the target
        // route into a "cover" over the previous page when the previous
        // route's meta.coveredBy matches the target path (string = 2nd path
        // segment, RegExp = whole path). The root view then renders the
        // previous page in <router-view> and the target in
        // <router-view name="cover">. Adding a RegExp for the quick-settings
        // path to the Launcher route meta keeps the Home visible under the
        // bar; any other route keeps its stock behaviour. If the meta cannot
        // be set, the plain stock route opens (with the backdrop below).
        sysRouter: function () { return root._V_SDK_ && root._V_SDK_.router; },
        quickTargets: function () {
          var R = this.sysRouter();
          var map = R && R.MODULE_ROUTE_MAP;
          if (!map || map.setting == null || !R.router || typeof R.router.match !== "function") return null;
          var plain = "/" + map.setting + "/setting/quickSetting";
          var found = R.router.match({ path: plain });
          if (!found || !found.matched || !found.matched.length) return null;
          return { plain: plain, overlay: this.coverQuick(R, map) };
        },
        coverQuick: function (R, map) {
          try {
            if (map.launcher == null) return false;
            var home = R.router.match({ path: "/" + map.launcher + "/Launcher" });
            var record = home && home.matched && home.matched[0];
            var meta = record && record.meta;
            if (!meta || typeof meta !== "object") return false;
            var cur = meta.coveredBy, rule = QUICK_COVER;
            function has(list) {
              return list.some(function (item) { return item === rule || (item && String(item) === String(rule)); });
            }
            if (cur == null) meta.coveredBy = [rule];
            else if (Array.isArray(cur)) { if (!has(cur)) cur.push(rule); }
            else if (typeof cur === "object" && Array.isArray(cur.include)) { if (!has(cur.include)) cur.include.push(rule); }
            else if (cur !== rule && String(cur) !== String(rule)) meta.coveredBy = [cur, rule];
            return true;
          } catch (_) { return false; }
        },
        pushRoute: function (path) {
          var R = this.sysRouter();
          var loc = { path: path, query: { vk: "T", from: "launcher" } };
          return sdk.router && typeof sdk.router.pushAbsolutePath === "function"
            ? sdk.router.pushAbsolutePath(loc) : R.push(loc);
        },
        openQuick: function () {
          var targets = null, opened = false;
          try { targets = this.quickTargets(); } catch (_) { targets = null; }
          if (targets) {
            try {
              var result = this.pushRoute(targets.plain);
              if (result && typeof result.catch === "function") result.catch(function () {});
              opened = true;
            } catch (_) { opened = false; }
          }
          if (!opened) {
            this.say(tr("quick_unavailable"));
            this.openSettings();
            return false;
          }
          this.focusQuickFirst();
          return true;
        },
        // The stock bar puts its first focus on list index 1 (normalMode:
        // beforeFocus -> focus2(1)) and ignores route queries. Once its list
        // has the focus, move it to index 0 ("All settings") through the
        // VList's own focus2(0). Fallback: Left key events.
        quickList: function () {
          var F = root._V_SDK_ && root._V_SDK_.focus;
          var node = F && typeof F.getFocusVue === "function" ? F.getFocusVue() : null;
          for (var depth = 0; node && depth < 40; depth++, node = node.$parent) {
            if (node.$options && node.$options.name === "quickSetting") {
              var normal = node.$refs && node.$refs.normalModeRef;
              var list = normal && normal.$refs && normal.$refs.normalListRef;
              return list && typeof list.focus2 === "function" ? list : null;
            }
          }
          return null;
        },
        focusQuickFirst: function () {
          var vm = this, tries = 0;
          clearTimeout(this._quickTimer);
          function attempt() {
            tries++;
            var list = null;
            try { list = vm.quickList(); } catch (_) { list = null; }
            if (list) {
              try { list.focus2(0); root.__deskboxQuickFocus = "focus2"; return; } catch (_) {}
            }
            if (tries < 15) { vm._quickTimer = setTimeout(attempt, 100); return; }
            root.__deskboxQuickFocus = "keys";
            vm.sendKeys(K.LEFT, QUICK_LEFT_STEPS);
          }
          this._quickTimer = setTimeout(attempt, 100);
        },
        sendKeys: function (code, count) {
          var target = root.dispatchEvent ? root : root.document;
          function fire(type) {
            var ev;
            try { ev = new root.KeyboardEvent(type, { keyCode: code, which: code, bubbles: true, cancelable: true }); }
            catch (_) { return; }
            try { target.dispatchEvent(ev); } catch (_) {}
          }
          for (var i = 0; i < count; i++) {
            (function (n) {
              setTimeout(function () { fire("keydown"); fire("keyup"); }, n * 120);
            }(i));
          }
        },
        // Persistent backdrop outside the router views: while a setting page
        // (Ajustes, plain quick bar) hides the Home, the screen shows the
        // active wallpaper instead of black. Only when the Home is under that
        // page in the stack, so live TV / HDMI video is never covered.
        mirrorLayer: function () {
          var doc = root.document;
          if (!doc || !doc.body || typeof doc.createElement !== "function") return null;
          var layer = root.__deskboxBackdrop;
          if (!layer || !layer.parentNode) {
            layer = doc.createElement("div");
            layer.id = "deskbox-backdrop";
            layer.style.cssText = "position:absolute;left:0;top:0;width:100%;height:100%;overflow:hidden;z-index:0;display:none;pointer-events:none";
            doc.body.insertBefore(layer, doc.body.firstChild);
            root.__deskboxBackdrop = layer;
          }
          return layer;
        },
        paintMirror: function () {
          var layer = this.mirrorLayer();
          if (!layer) return;
          var wp = this.allWallpapers()[this.savedWallpaperIndex()] || WALLPAPERS[0];
          var key = wp.id === "dynamic" ? "dynamic:" + this.tint() : wp.id;
          if (layer.getAttribute && layer.getAttribute("data-wp") === key) return;
          while (layer.firstChild) layer.removeChild(layer.firstChild);
          var parts = this.backgroundLayers(wp).slice();
          if (wp.texture) parts.push({ backgroundImage: "url(" + JSON.stringify(wp.texture) + ")",
            backgroundRepeat: "repeat", opacity: String(wp.texOpacity || 0.6) });
          parts.forEach(function (style) {
            var div = root.document.createElement("div");
            div.style.cssText = "position:absolute;left:0;top:0;width:100%;height:100%";
            Object.keys(style).forEach(function (prop) { div.style[prop] = style[prop]; });
            layer.appendChild(div);
          });
          if (layer.setAttribute) layer.setAttribute("data-wp", key);
        },
        syncMirror: function () {
          var R = this.sysRouter();
          var layer = root.__deskboxBackdrop;
          var stack = R && R.STACK && Array.isArray(R.STACK.value) ? R.STACK.value : [];
          var current = stack[stack.length - 1];
          var show = !!current && current.moduleName === "setting" &&
            stack.some(function (page) { return page.moduleName === "launcher"; });
          if (show) { this.paintMirror(); layer = root.__deskboxBackdrop; }
          if (layer) layer.style.display = show ? "block" : "none";
          return show;
        },
        watchRoutes: function () {
          var R = this.sysRouter();
          root.__deskboxHome = this;
          if (root.__deskboxRouteHook || !R || !R.router || typeof R.router.afterEach !== "function") return;
          root.__deskboxRouteHook = true;
          R.router.afterEach(function () {
            var home = root.__deskboxHome;
            if (!home) return;
            try { home.syncMirror(); } catch (_) {}
          });
        },
        openWallpaper: function () {
          this.overlay = "wallpaper";
          this.loadCustomWallpapers();
          this.wpIndex = Math.max(0, this.savedWallpaperIndex());
        },
        saveWallpaper: function () {
          var wp = this.allWallpapers()[this.wpIndex] || WALLPAPERS[0];
          this.wallpaper = wp.id;
          remember(KEY.wallpaper, wp.id);
          this.overlay = "";
          this.releasePreviews();
          this.say(tr("wp_saved", { name: wpLabel(wp) }));
        },
        libStartRow: function () {
          var total = this.apps.length;
          return Math.max(0, Math.min(Math.floor(this.libIndex / LIB_COLS) - 2,
            Math.max(0, Math.ceil(total / LIB_COLS) - LIB_ROWS)));
        },
        // [from, to) app indexes rendered: visible rows + 1 margin row. The
        // margin row is added just after the first paint (libMargin), so
        // opening the library costs only the visible rows.
        libRenderRange: function () {
          var total = this.apps.length, totalRows = Math.ceil(total / LIB_COLS);
          var first = this.libStartRow(), last = Math.min(totalRows, first + LIB_ROWS);
          if (this.libMargin) {
            if (last < totalRows) last++;
            else if (first > 0) first--;
          }
          return { from: first * LIB_COLS, to: Math.min(total, last * LIB_COLS) };
        },
        openLibrary: function () {
          var vm = this;
          this.overlay = "library";
          this.libFocus = "grid";
          this.libIndex = 0;
          this.libMargin = false;
          clearTimeout(this._libTimer);
          this._libTimer = setTimeout(function () {
            if (vm.overlay === "library") vm.libMargin = true;
          }, LIB_MARGIN_DELAY);
        },
        openPicker: function () {
          this.overlay = "inputs";
          var current = 0, ports = this.ports();
          for (var i = 0; i < ports.length; i++) {
            if (!this.isTuner(ports[i]) && this.signalOf(ports[i])) { current = i; break; }
          }
          this.pickIndex = current;
        },
        openKeys: function () {
          this.overlay = "keys";
          this.keysIndex = 0;
          this.capturing = "";
          this.keysMsg = "";
        },
        closeOverlay: function () {
          var from = this.overlay;
          this.overlay = "";
          this.libFocus = "grid";
          this.capturing = "";
          if (from === "library") {
            this.zone = "apps";
            clearTimeout(this._libTimer);
            this.libMargin = false;
          }
          // Leaving the picker without OK keeps the saved wallpaper.
          if (from === "wallpaper") {
            this.wpIndex = Math.max(0, this.savedWallpaperIndex());
            this.releasePreviews();
          }
        },
        // Picker closed: its thumbnails are gone from the render tree; also
        // drop the cached image data of every picture except the saved one.
        releasePreviews: function () {
          var cache = this._wpCache || {}, keep = {};
          if (cache[this.wallpaper] !== undefined) keep[this.wallpaper] = cache[this.wallpaper];
          this._wpCache = keep;
        },
        activateDock: function (item) {
          var vm = this;
          if (!item) return;
          if (item.type === "input") {
            this.run(function () { return vm._platform.changeSource(item.source.sourceId); });
          } else if (item.type === "library") this.openLibrary();
          else if (item.type === "picker") this.openPicker();
          else if (item.type === "settings") this.openSettings();
          else if (item.type === "wallpaper") this.openWallpaper();
          else if (item.type === "keys") this.openKeys();
        },
        activate: function () {
          var vm = this;
          if (this.overlay === "wallpaper") { this.saveWallpaper(); return; }
          if (this.overlay === "library") {
            if (this.libFocus === "fav") { this.toggleFavorite(this.apps[this.libIndex]); return; }
            var chosen = this.apps[this.libIndex];
            if (!chosen) return;
            this.closeOverlay();
            this.run(function () { return vm._platform.launchApp(chosen.appId); });
            return;
          }
          if (this.overlay === "inputs") {
            var source = this.ports()[this.pickIndex];
            if (!source) return;
            this.closeOverlay();
            this.run(function () { return vm._platform.changeSource(source.sourceId); });
            return;
          }
          if (this.zone === "inputs") { this.activateDock(this.dockItems()[this.inputIndex]); return; }
          var app = this.shelf()[this.appIndex];
          if (!app) return;
          this.run(function () { return vm._platform.launchApp(app.appId); });
        }
      },

      render: function (h) {
        var vm = this;
        var scale = this.width / 1920;
        // eslint-disable-next-line no-unused-expressions
        this.favRev;
        function abs(x, y, w, height, more) {
          var style = { position: "absolute", left: px(x), top: px(y) };
          if (w != null) style.width = px(w);
          if (height != null) style.height = px(height);
          return assign(style, more);
        }
        function labelText(size, color, weight, extra) {
          return assign({
            fontSize: px(size), color: color, fontWeight: weight || 400,
            lineHeight: 1.2, whiteSpace: "nowrap", overflow: "hidden",
            textOverflow: "ellipsis"
          }, extra);
        }
        function text(value, size, color, weight, extra) {
          var key = extra && extra.key;
          if (key) { extra = assign({}, extra); delete extra.key; }
          return h("div", key ? { key: key, style: labelText(size, color, weight, extra) }
            : { style: labelText(size, color, weight, extra) }, [value]);
        }
        // Icon slot: neutral #161B24 frame; the art sits inset by ICON_PAD with
        // contain + center, so square VIDAA icons are never cropped and never
        // touch the focus outline.
        function iconBox(icon, w, height, name, more) {
          var pad = ICON_PAD;
          var slot = assign({ position: "relative", width: px(w), height: px(height),
            backgroundColor: "#161B24", flexShrink: 0, overflow: "hidden" }, more);
          var art;
          if (icon) {
            art = h("div", { style: abs(pad, pad, w - 2 * pad, height - 2 * pad, {
              backgroundImage: "url(" + JSON.stringify(icon) + ")",
              backgroundSize: "contain", backgroundRepeat: "no-repeat", backgroundPosition: "center"
            }) });
          } else {
            art = h("div", { style: abs(pad, pad, w - 2 * pad, height - 2 * pad, {
              display: "flex", alignItems: "center", justifyContent: "center",
              fontSize: px(Math.min(56, Math.round(height / 2))), color: "#7f8fa3", fontWeight: 700
            }) }, [String(name || "?").slice(0, 1).toUpperCase()]);
          }
          return h("div", { style: slot }, [art]);
        }
        // Five-point star from three border triangles (Cobalt has no clip-path).
        function star(size, more) {
          var s = size / 200;
          function tri(l, r, b, extra) {
            return assign({ position: "absolute", width: 0, height: 0,
              borderLeft: px(l * s) + " solid transparent", borderRight: px(r * s) + " solid transparent",
              borderBottom: px(b * s) + " solid " + GOLD }, extra);
          }
          return h("div", { style: assign({ position: "relative", width: px(size), height: px(size),
            flexShrink: 0 }, more) }, [
            h("div", { style: tri(100, 100, 70, { left: 0, top: px(66 * s), transform: "rotate(35deg)" }) }, [
              h("div", { style: tri(30, 30, 80, { left: px(-65 * s), top: px(-45 * s), transform: "rotate(-35deg)" }) }),
              h("div", { style: tri(100, 100, 70, { left: px(-105 * s), top: px(3 * s), transform: "rotate(-70deg)" }) })
            ])
          ]);
        }
        function sep() {
          return h("div", { style: { width: px(6), height: px(6), borderRadius: "50%",
            backgroundColor: "#5b6b80", margin: "0 18px", flexShrink: 0 } });
        }
        function dot(size, color, more) {
          return h("div", { style: assign({
            width: px(size), height: px(size), borderRadius: "50%", backgroundColor: color
          }, more) });
        }
        // Settings mark: square with a thick border and a center dot.
        function gear(cx, cy, size, color) {
          var b = Math.max(3, Math.round(size / 6)), d = Math.max(4, Math.round(size / 4));
          var x0 = Math.round(cx - size / 2), y0 = Math.round(cy - size / 2);
          return [
            h("div", { style: abs(x0, y0, size - 2 * b, size - 2 * b, { border: b + "px solid " + color,
              borderRadius: px(Math.round(size / 5)) }) }),
            h("div", { style: abs(Math.round(cx - d / 2), Math.round(cy - d / 2), d, d,
              { borderRadius: "50%", backgroundColor: color }) })
          ];
        }
        function screenIcon(cx, cy, color) {
          return [
            h("div", { style: abs(cx - 26, cy - 17, 48, 30, {
              border: "2px solid " + color, borderRadius: px(6) }) }),
            h("div", { style: abs(cx - 12, cy + 19, 24, 2, { backgroundColor: color, borderRadius: px(1) }) })
          ];
        }
        function pickerIcon(cx, cy) {
          var nodes = screenIcon(cx - 6, cy, "rgba(232,238,246,0.85)");
          nodes.push(h("div", { style: abs(cx + 24, cy - 22, 12, 12, { borderRadius: "50%",
            backgroundColor: ACCENT }) }));
          nodes.push(h("div", { style: abs(cx - 18, cy - 4, 18, 2, { backgroundColor: ACCENT }) }));
          nodes.push(h("div", { style: abs(cx - 4, cy - 8, 6, 6, { borderTop: "2px solid " + ACCENT,
            borderRight: "2px solid " + ACCENT, transform: "rotate(45deg)" }) }));
          return nodes;
        }
        function appsIcon(cx, cy) {
          var cells = [], dx, dy;
          for (dy = 0; dy < 2; dy++) for (dx = 0; dx < 2; dx++) {
            cells.push(h("div", { style: abs(cx - 21 + dx * 24, cy - 21 + dy * 24, 18, 18, {
              borderRadius: px(4),
              backgroundColor: dx === 1 && dy === 0 ? ACCENT : "rgba(232,238,246,0.85)" }) }));
          }
          return cells;
        }
        // Remote outline with a key grid.
        function remoteIcon(cx, cy) {
          var c = "rgba(232,238,246,0.85)", nodes = [
            h("div", { style: abs(cx - 15, cy - 30, 26, 56, { border: "2px solid " + c, borderRadius: px(10) }) }),
            h("div", { style: abs(cx - 5, cy - 21, 10, 10, { borderRadius: "50%", backgroundColor: ACCENT }) })
          ];
          for (var r = 0; r < 2; r++) for (var q = 0; q < 2; q++) {
            nodes.push(h("div", { style: abs(cx - 8 + q * 10, cy - 1 + r * 10, 6, 6, { borderRadius: px(2), backgroundColor: c }) }));
          }
          return nodes;
        }
        // Landscape frame: border box, sun dot and a border-triangle mountain.
        function wallpaperIcon(cx, cy) {
          var c = "rgba(232,238,246,0.85)";
          return [
            h("div", { style: abs(cx - 28, cy - 20, 52, 36, { border: "2px solid " + c, borderRadius: px(6),
              overflow: "hidden" }) }, [
              h("div", { style: abs(6, 20, 0, 0, { borderLeft: "14px solid transparent",
                borderRight: "14px solid transparent", borderBottom: "16px solid " + ACCENT }) }),
              h("div", { style: abs(22, 14, 0, 0, { borderLeft: "11px solid transparent",
                borderRight: "11px solid transparent", borderBottom: "22px solid " + c }) })
            ]),
            h("div", { style: abs(cx + 8, cy - 14, 9, 9, { borderRadius: "50%", backgroundColor: GOLD }) })
          ];
        }
        function badge() {
          return text(tr("signal"), 14, "#052e1c", 700, { position: "absolute", right: px(14), top: px(12),
            backgroundColor: GREEN, borderRadius: px(11), padding: "3px 10px" });
        }
        function sameName(a, b) {
          return a.replace(/\s+/g, "").toLowerCase() === b.replace(/\s+/g, "").toLowerCase();
        }
        function codesText(codes) {
          return codes.length ? codes.map(function (c) {
            return c + (keyName(c) ? " " + keyName(c) : "");
          }).join(",  ") : "—";
        }

        var nodes = [];
        var homeFocus = vm.overlay === "";

        // wallpaper (+ optional PNG tile) + readability veil -----------------
        var wp = vm.currentWallpaper();
        // Every top-level node has a fixed key: nodes come and go (name label,
        // chevrons, texture, overlays) and an unkeyed list would let Vue patch
        // one element into another. A dock card reusing the rotated chevron
        // element animated from rotate(45deg) on the TV.
        nodes.push(h("div", { key: "wp-base", attrs: { "data-wallpaper": wp.id }, style: abs(0, 0, 1920, 1080, { backgroundColor: "#05080b" }) },
          vm.backgroundLayers(wp).map(function (layer) {
            return h("div", { style: abs(0, 0, 1920, 1080, layer) });
          })));
        if (wp.texture) {
          nodes.push(h("div", { key: "wp-texture", style: abs(0, 0, 1920, 1080, {
            backgroundImage: "url(" + JSON.stringify(wp.texture) + ")", backgroundRepeat: "repeat",
            backgroundPosition: "0 0", opacity: wp.texOpacity || 0.6
          }) }));
        }
        nodes.push(h("div", { key: "veil", style: abs(0, 0, 1920, 1080, {
          background: "linear-gradient(180deg, rgba(0,0,0,0.28) 0%, rgba(0,0,0,0) 20%, rgba(0,0,0,0) 56%, rgba(0,0,0,0.66) 100%)"
        }) }));

        // top bar: status left, clock + date centered on the full width -------
        var topText = vm.toast || (vm.error ? vm.error : tr("connected"));
        nodes.push(h("div", { key: "status", style: { position: "absolute", left: px(STAGE_LEFT), top: 0, height: px(72),
          display: "flex", alignItems: "center", maxWidth: px(600) } }, [
          dot(10, vm.error && !vm.toast ? "#f87171" : GREEN, { marginRight: px(10), flexShrink: 0 }),
          text(topText, 20, vm.error && !vm.toast ? "#fecaca" : "#c9d4e2", 500,
            { textShadow: "0 1px 2px rgba(0,0,0,0.8)", maxWidth: px(340) }),
          h("div", { style: { width: px(1), height: px(22), backgroundColor: "rgba(255,255,255,0.18)",
            margin: "0 18px", flexShrink: 0 } }),
          text(DEVICE, 20, "#8fa0b5", 400, { textShadow: "0 1px 2px rgba(0,0,0,0.8)", maxWidth: px(200) })
        ]));
        nodes.push(h("div", { key: "clock", style: {
          position: "absolute", left: px(660), top: 0, width: px(600), height: px(72),
          lineHeight: px(72), textAlign: "center", whiteSpace: "nowrap",
          textShadow: "0 1px 3px rgba(0,0,0,0.85)"
        } }, [
          h("span", { style: { fontSize: px(32), fontWeight: 500, color: "#ffffff" } }, [vm.clockText()]),
          h("span", { style: { fontSize: px(22), fontWeight: 500, color: "#9fb0c4" } }, ["  •  " + vm.dateText()])
        ]));

        // apps row: every card keeps the same 144px layout box; the focused one
        // only changes transform (scale from the bottom center) and z-index, so
        // moving the focus never reflows the row.
        var shelf = vm.shelf();
        var start = vm.appWindowStart();
        var appCards = [];
        var focusSlot = -1, focusApp = null;
        var inner = CARD - 2 * CARD_BORDER;
        if (!shelf.length) {
          appCards.push(text(vm.loading ? tr("loading") : tr("no_apps"), 22, "#7f8fa3", 500,
            { alignSelf: "center" }));
        }
        shelf.slice(start, start + VISIBLE).forEach(function (app, offset) {
          var i = start + offset;
          var focused = homeFocus && vm.zone === "apps" && vm.appIndex === i;
          if (focused) { focusSlot = offset; focusApp = app; }
          appCards.push(h("div", {
            attrs: { role: "button", "aria-label": app.appName, tabindex: focused ? "0" : "-1" },
            style: {
              position: "relative", flex: "0 0 " + px(inner), width: px(inner), height: px(inner),
              marginLeft: offset === 0 ? 0 : px(GAP),
              borderRadius: px(14), overflow: "hidden", backgroundColor: "#141922",
              border: CARD_BORDER + "px solid " + (focused ? ACCENT : "rgba(255,255,255,0.06)"),
              transform: focused ? "scale(" + FOCUS_SCALE + ")" : "scale(1)",
              transformOrigin: "50% 100%", zIndex: focused ? 5 : 1,
              transition: "transform 150ms ease-out, opacity 150ms ease-out", cursor: "default"
            },
            on: { click: function () { vm.zone = "apps"; vm.appIndex = i; vm.activate(); } }
          }, [iconBox(iconOf(app), inner, inner, app.appName)]));
        });
        nodes.push(h("div", { key: "apps-row", attrs: { "data-row": "apps" }, style: {
          position: "absolute", left: px(SHELF_LEFT), top: px(SHELF_BASE - CARD), width: px(STAGE_W), height: px(CARD),
          display: "flex", alignItems: "flex-end", flexWrap: "nowrap"
        } }, appCards));
        // Name of the focused app above its scaled card; slides with transform.
        if (focusApp) {
          var nameW = 320;
          nodes.push(h("div", { key: "app-name", attrs: { "data-hint": "app-name" }, style: abs(SHELF_LEFT + CARD / 2 - nameW / 2,
            Math.round(SHELF_BASE - CARD * FOCUS_SCALE - 44), nameW, 34, {
              transform: "translateX(" + px(focusSlot * (CARD + GAP)) + ")",
              transition: "transform 150ms ease-out, opacity 150ms ease-out"
            }) }, [
            text(focusApp.appName, 24, "#ffffff", 600, { textAlign: "center", lineHeight: px(34),
              textShadow: "0 1px 3px rgba(0,0,0,0.85)" })
          ]));
        }
        // Scroll hints: CSS chevrons when favorites are hidden on either side.
        var arrowY = SHELF_BASE - CARD / 2 - 11;
        function chevron(x, dir, name, y) {
          return h("div", { key: "hint-" + name, attrs: { "data-hint": name }, style: abs(x, y == null ? arrowY : y, 16, 16, {
            borderTop: "4px solid #e8eef6", borderRight: "4px solid #e8eef6", borderRadius: px(2),
            transform: dir > 0 ? "rotate(45deg)" : "rotate(-135deg)", opacity: 0.75,
            transition: "opacity 150ms ease-out"
          }) });
        }
        if (start > 0) nodes.push(chevron(ARROW_LEFT, -1, "more-left"));
        if (start + VISIBLE < shelf.length) nodes.push(chevron(ARROW_RIGHT, 1, "more-right"));

        // dock row: inputs with signal, then shortcuts; 4 visible ---------------
        var dock = vm.dockItems();
        var dockStart = vm.dockWindowStart();
        var dw = DOCK_W - 4, dcx = Math.round(dw / 2);
        // Scroll hints on the dock too, when cards are hidden on either side.
        var dockArrowY = DOCK_TOP + DOCK_H / 2 - 11;
        if (dock.length > DOCK_VISIBLE && dockStart > 0) nodes.push(chevron(ARROW_LEFT, -1, "dock-more-left", dockArrowY));
        if (dock.length > DOCK_VISIBLE && dockStart + DOCK_VISIBLE < dock.length) {
          nodes.push(chevron(ARROW_RIGHT, 1, "dock-more-right", dockArrowY));
        }
        dock.slice(dockStart, dockStart + DOCK_VISIBLE).forEach(function (item, slot) {
          var s = dockStart + slot;
          var focused = homeFocus && vm.zone === "inputs" && vm.inputIndex === s;
          var content = [], label, sub = "";
          if (item.type === "input") {
            label = vm.sourceName(item.source);
            var port = vm.portName(item.source);
            if (!sameName(port, label)) sub = port;
            content = content.concat(screenIcon(dcx, 54, "rgba(232,238,246,0.85)"));
            content.push(badge());
          } else if (item.type === "library") {
            label = tr("all_apps");
            content = content.concat(appsIcon(dcx, 54));
          } else if (item.type === "picker") {
            label = tr("inputs_tile");
            content = content.concat(pickerIcon(dcx, 54));
          } else if (item.type === "settings") {
            label = tr("settings");
            content = content.concat(gear(dcx, 52, 34, "rgba(232,238,246,0.85)"));
          } else if (item.type === "wallpaper") {
            label = tr("wallpaper");
            sub = wpLabel(vm.allWallpapers()[vm.savedWallpaperIndex()] || WALLPAPERS[0]);
            content = content.concat(wallpaperIcon(dcx, 54));
          } else {
            label = tr("keys");
            content = content.concat(remoteIcon(dcx, 52));
          }
          var subW = item.type === "wallpaper" ? 170 : 110;
          content.push(text(label, 22, "#ffffff", 500, {
            position: "absolute", left: px(20), bottom: px(14), maxWidth: px(sub ? dw - 70 - subW : dw - 54)
          }));
          if (sub) {
            content.push(text(sub, 16, "#8fa0b5", 400, {
              position: "absolute", left: px(dw - 32 - subW), bottom: px(17), width: px(subW), textAlign: "right"
            }));
          }
          nodes.push(h("div", {
            key: "dock-" + item.type + (item.source ? "-" + item.source.sourceId : ""),
            attrs: { role: "button", "aria-label": label, tabindex: focused ? "0" : "-1" },
            style: {
              position: "absolute", left: px(STAGE_LEFT + slot * (DOCK_W + DOCK_GAP)), top: px(DOCK_TOP), width: px(dw), height: px(DOCK_H - 4),
              borderRadius: px(14), backgroundColor: "rgba(18,22,28,0.85)",
              border: "2px solid " + (focused ? ACCENT : "rgba(255,255,255,0.08)"),
              overflow: "hidden",
              transform: focused ? "scale(1.02)" : "scale(1)",
              transition: "transform 150ms ease-out, opacity 150ms ease-out",
              zIndex: focused ? 10 : 1, cursor: "default"
            },
            on: { click: function () { vm.zone = "inputs"; vm.inputIndex = s; vm.activate(); } }
          }, content));
        });

        // library overlay (opaque) --------------------------------------------
        if (this.overlay === "library") {
          var overlay = [];
          var cols = LIB_COLS, rows = LIB_ROWS, cw = LIB_CW, ch = LIB_CH, gx = LIB_GX, gy = LIB_GY;
          var total = this.apps.length;
          var current = this.apps[this.libIndex];
          var currentFav = this.isFavorite(current);
          var favFocused = this.libFocus === "fav";
          var favKeys = this.boundTo("toggle_favorite");
          var startRow = this.libStartRow();
          var range = this.libRenderRange();

          overlay.push(text(tr("all_apps"), 36, "#ffffff", 600, { position: "absolute", left: px(STAGE_LEFT), top: px(44) }));
          overlay.push(h("div", { style: { position: "absolute", left: px(STAGE_LEFT), top: px(104), height: px(32),
            display: "flex", alignItems: "center" } }, [
            text(tr("hint_open"), 20, "#c9d4e2", 500),
            sep(),
            text(favKeys.length ? tr("fav_key", { key: favKeys[0] + (keyName(favKeys[0]) ? " " + keyName(favKeys[0]).split("/")[0] : "") })
              : tr("fav_button"), 20, "#c9d4e2", 500),
            sep(),
            text(tr("hint_close"), 20, "#c9d4e2", 500)
          ]));
          var favLabel = tr(currentFav ? "fav_remove" : "fav_add", { name: current ? current.appName : "" });
          var pillW = Math.min(560, 100 + Math.round(favLabel.length * 11.5));
          overlay.push(h("div", {
            attrs: { role: "button", "aria-label": favLabel, tabindex: favFocused ? "0" : "-1" },
            style: {
              position: "absolute", left: px(STAGE_LEFT + STAGE_W - pillW), top: px(52), width: px(pillW - 50), height: px(50),
              padding: "0 22px", borderRadius: px(28), overflow: "hidden",
              display: "flex", alignItems: "center",
              backgroundColor: favFocused ? "#1b2a3a" : "#141922",
              border: "3px solid " + (favFocused ? ACCENT : "rgba(255,255,255,0.12)"),
              transform: favFocused ? "scale(1.04)" : "scale(1)", transformOrigin: "100% 50%",
              transition: "transform 150ms ease-out, opacity 150ms ease-out"
            },
            on: { click: function () { vm.libFocus = "fav"; vm.activate(); } }
          }, [
            star(22, { marginRight: px(12), opacity: currentFav ? 1 : 0.55 }),
            text(favLabel, 20, "#ffffff", 600, { minWidth: 0 })
          ]));
          if (vm.toast) {
            overlay.push(text(vm.toast, 18, GOLD, 500, { key: "toast", position: "absolute", left: px(STAGE_LEFT + STAGE_W - 560), top: px(120),
              width: px(560), textAlign: "right" }));
          }
          // Virtualized grid: only the visible rows plus one margin row (next
          // row, or the previous one at the end) exist. Cells sit at their
          // absolute row inside a track moved with translateY and are keyed by
          // app, so a scroll changes one transform and adds/removes one row
          // instead of moving every cell. The viewport clips the margin row.
          var pitch = ch + gy, gridTop = LIB_TOP - 14, gridH = rows * pitch + 6;
          var totalRows = Math.ceil(total / cols);
          var cells = [];
          for (var i = range.from; i < range.to; i++) {
            var app = this.apps[i];
            var rowOf = Math.floor(i / cols);
            var isFocused = this.libIndex === i;
            var fav = this.isFavorite(app);
            var bw = 3;
            var strip = [];
            if (fav) strip.push(star(20, { marginRight: px(6) }));
            strip.push(text(app.appName, 20, "#ffffff", 500, { flex: "1 1 auto", minWidth: 0 }));
            (function (index, focused, x, y, bw, key) {
              cells.push(h("div", {
                key: key,
                attrs: { "data-lib-index": String(index) },
                style: {
                  position: "absolute", left: px(x), top: px(y), width: px(cw - 2 * bw), height: px(ch - 2 * bw),
                  borderRadius: px(12), overflow: "hidden", backgroundColor: "#141922",
                  border: bw + "px solid " + (focused ? (favFocused ? "#5b6b80" : ACCENT) : "rgba(255,255,255,0.07)"),
                  display: "flex", flexDirection: "column",
                  transform: focused && !favFocused ? "scale(1.04)" : "scale(1)",
                  transition: "transform 150ms ease-out, opacity 150ms ease-out"
                },
                on: { click: function () { vm.libIndex = index; vm.libFocus = "grid"; vm.activate(); } }
              }, [
                iconBox(iconOf(app), cw - 2 * bw, ch - 2 * bw - 44, app.appName),
                h("div", { style: { height: px(44), flexShrink: 0, backgroundColor: "#11161F",
                  display: "flex", alignItems: "center", padding: "0 12px" } }, strip)
              ]));
            }(i, isFocused, STAGE_LEFT + (i % cols) * (cw + gx), rowOf * pitch, bw, "lib-" + appId(app) + "-" + i));
          }
          overlay.push(h("div", { key: "lib-viewport", attrs: { "data-lib-viewport": "1" }, style: abs(0, gridTop, 1920, gridH, { overflow: "hidden" }) }, [
            h("div", { attrs: { "data-lib-track": "1" }, style: abs(0, 0, 1920, Math.max(1, totalRows) * pitch, {
              transform: "translateY(" + px(14 - startRow * pitch) + ")" }) }, cells)
          ]));
          if (!total) overlay.push(text(tr("no_apps"), 24, "#7f8fa3", 500,
            { position: "absolute", left: px(STAGE_LEFT), top: px(200) }));
          nodes.push(h("div", { key: "ov-library", style: abs(0, 0, 1920, 1080, { backgroundColor: "#0B0E14", zIndex: 100 }) }, overlay));
        }

        // panel helper for the input picker and the keys modal ------------------
        function panel(title, hints, panelW, panelH, children) {
          var panelY = Math.max(90, Math.round((1080 - panelH) / 2));
          var hintNodes = [];
          hints.forEach(function (hint, n) {
            if (n) hintNodes.push(sep());
            hintNodes.push(text(hint, 18, "#8fa0b5", 400));
          });
          var inner = [
            text(title, 32, "#ffffff", 600, { position: "absolute", left: px(36), top: px(30) }),
            h("div", { style: { position: "absolute", left: px(panelW - 436), top: px(38), width: px(400), height: px(30),
              display: "flex", alignItems: "center", justifyContent: "flex-end" } }, hintNodes)
          ].concat(children);
          return h("div", { key: "ov-" + title, style: abs(0, 0, 1920, 1080, { backgroundColor: "rgba(5,8,11,0.94)", zIndex: 100 }) }, [
            h("div", { style: abs(Math.round((1920 - panelW) / 2), panelY, panelW - 2, panelH - 2, {
              backgroundColor: "#0B0E14", borderRadius: px(18), border: "1px solid rgba(255,255,255,0.10)" }) }, inner)
          ]);
        }
        function row(r, top, rowW, rowH, focused, children, onClick) {
          return h("div", {
            style: {
              position: "absolute", left: px(24), top: px(top), width: px(rowW - 6), height: px(rowH - 6),
              borderRadius: px(12),
              backgroundColor: focused ? "#1b2a3a" : "#141922",
              border: "3px solid " + (focused ? ACCENT : "rgba(255,255,255,0.06)"),
              transform: focused ? "scale(1.02)" : "scale(1)",
              transition: "transform 150ms ease-out, opacity 150ms ease-out"
            },
            on: { click: onClick }
          }, children);
        }

        // input picker overlay ----------------------------------------------
        if (this.overlay === "inputs") {
          var list = this.ports();
          var rowH = 76, pickW = 720;
          var rowsOut = [];
          if (!list.length) rowsOut.push(text(tr("no_inputs"), 22, "#7f8fa3", 500,
            { position: "absolute", left: px(36), top: px(110) }));
          list.forEach(function (input, r) {
            var name = vm.sourceName(input), port = vm.portName(input);
            var cells = [
              text(name, 24, "#ffffff", 500, { position: "absolute", left: px(21), top: px(15), maxWidth: px(360) })
            ];
            if (!sameName(port, name)) cells.push(text(port, 18, "#8fa0b5", 400, { position: "absolute", left: px(397), top: px(20) }));
            if (vm.signalOf(input) && !vm.isTuner(input)) cells.push(badge());
            rowsOut.push(row(r, 100 + r * rowH, pickW - 48, rowH - 10, vm.pickIndex === r, cells,
              function () { vm.pickIndex = r; vm.activate(); }));
          });
          nodes.push(panel(tr("inputs_title"), [tr("hint_switch"), tr("hint_close")], pickW,
            150 + Math.max(1, list.length) * rowH, rowsOut));
        }

        // keys modal: live capture + bindings ---------------------------------
        if (this.overlay === "keys") {
          var keyW = 1000, kRowH = 84;
          var live = vm.lastKey;
          var kids = [];
          var liveTitle = vm.capturing
            ? tr("keys_press_for", { action: actionLabel(vm.capturing) })
            : tr("keys_press_any");
          kids.push(text(liveTitle, 20, vm.capturing ? GOLD : "#c9d4e2", 500,
            { position: "absolute", left: px(36), top: px(92), maxWidth: px(keyW - 72) }));
          kids.push(h("div", { style: abs(36, 126, keyW - 74, 88, { backgroundColor: "#141922", borderRadius: px(14),
            border: "1px solid " + (vm.capturing ? GOLD : "rgba(255,255,255,0.10)") }) }, [
            text(live ? String(live.code) : "—", 44, "#ffffff", 600, { position: "absolute", left: px(24), top: px(16), width: px(220) }),
            text(live ? (live.name || tr("keys_no_name")) : tr("keys_none"), 24, "#9fb0c4", 500,
              { position: "absolute", left: px(250), top: px(28), width: px(keyW - 74 - 274) })
          ]));
          ACTIONS.concat([{ id: "" }]).forEach(function (action, r) {
            var focused = vm.keysIndex === r && !vm.capturing;
            var cells = [text(action.id ? actionLabel(action.id) : tr("act_clear"), 22, action.id ? "#ffffff" : "#fca5a5", 500,
              { position: "absolute", left: px(21), top: px(12), maxWidth: px(420) })];
            if (action.id) {
              cells.push(text(codesText(vm.boundTo(action.id)), 18, "#8fa0b5", 400,
                { position: "absolute", left: px(21), top: px(44), maxWidth: px(keyW - 120) }));
            }
            kids.push(row(r, 236 + r * kRowH, keyW - 48, kRowH - 8, focused, cells,
              function () { vm.keysIndex = r; vm.handleKey(K.ENTER, false); }));
          });
          kids.push(text(vm.keysMsg || (vm.capturing ? tr("keys_cancel_hint") : tr("keys_help")), 18,
            vm.keysMsg ? GOLD : "#8fa0b5", 400,
            { position: "absolute", left: px(36), top: px(236 + (ACTIONS.length + 1) * kRowH + 10), maxWidth: px(keyW - 72) }));
          nodes.push(panel(tr("keys"), [tr("hint_bind"), tr("hint_close")], keyW,
            236 + (ACTIONS.length + 1) * kRowH + 60, kids));
        }

        // wallpaper picker: opaque bottom panel; the screen above previews the
        // focused choice live. Thumbnails are the real 1920x1080 backgrounds
        // scaled down; PNG tiles stay at their native size (no blur).
        if (this.overlay === "wallpaper") {
          var tw = 278, th = 156, tgap = 20, tTop = 124, panelTop = 592;
          var options = vm.allWallpapers();
          var savedIndex = vm.savedWallpaperIndex();
          var wpStart = vm.wpWindowStart();
          var pane = [
            text(tr("wallpaper"), 34, "#ffffff", 600, { position: "absolute", left: px(STAGE_LEFT), top: px(28) }),
            text(tr("wp_hint", { dir: WP_DIR }), 18, "#8fa0b5", 400,
              { position: "absolute", left: px(STAGE_LEFT), top: px(80), maxWidth: px(1000) }),
            h("div", { style: { position: "absolute", left: px(STAGE_LEFT + STAGE_W - 800), top: px(36), width: px(800), height: px(30),
              display: "flex", alignItems: "center", justifyContent: "flex-end" } }, [
              text(tr("hint_preview"), 18, "#8fa0b5", 400), sep(),
              text(tr("hint_save"), 18, "#8fa0b5", 400), sep(),
              text(tr("hint_cancel"), 18, "#8fa0b5", 400)
            ])
          ];
          var thumbArrowY = tTop + th / 2 - 11;
          if (wpStart > 0) pane.push(chevron(ARROW_LEFT, -1, "wp-more-left", thumbArrowY));
          if (wpStart + WP_PANEL_VISIBLE < options.length) pane.push(chevron(ARROW_RIGHT, 1, "wp-more-right", thumbArrowY));
          options.slice(wpStart, wpStart + WP_PANEL_VISIBLE).forEach(function (option, slot) {
            var n = wpStart + slot;
            var focused = vm.wpIndex === n;
            var innerW = tw - 6, innerH = th - 6;
            var thumb;
            if (option.image) {
              // Real photo: drawn at thumbnail size (cover), no 1920px layer.
              var url = vm.imageUrl(option);
              thumb = [h("div", { style: abs(0, 0, innerW, innerH, url ? { backgroundImage: url,
                backgroundSize: "cover", backgroundPosition: "center", backgroundRepeat: "no-repeat" }
                : { backgroundColor: "#141922" }) }, url ? [] : [
                text(tr("wp_unavailable"), 16, "#fca5a5", 500, { position: "absolute", left: px(14), top: px(60) })
              ])];
            } else {
              // Gradients redrawn at thumbnail size (px radii scaled): no
              // 1920x1080 layers per thumbnail for the GPU to keep.
              thumb = vm.backgroundLayers(option).map(function (layer) {
                return h("div", { style: abs(0, 0, innerW, innerH, scaleLayer(layer, innerW / 1920)) });
              });
            }
            if (option.texture) {
              thumb.push(h("div", { style: abs(0, 0, innerW, innerH, {
                backgroundImage: "url(" + JSON.stringify(option.texture) + ")", backgroundRepeat: "repeat",
                opacity: option.texOpacity || 0.6 }) }));
            }
            if (option.id === "dynamic") {
              TINTS.slice(0, 4).forEach(function (_, c) {
                thumb.push(dot(14, ["#38BDF8", "#10B981", "#8B5CF6", "#F59E0B"][c],
                  { position: "absolute", left: px(16 + c * 22), top: px(innerH - 30) }));
              });
            }
            if (n === savedIndex) {
              thumb.push(text(tr("current"), 14, "#052e1c", 700, { position: "absolute", left: px(10), top: px(10),
                backgroundColor: GREEN, borderRadius: px(11), padding: "3px 10px" }));
            }
            var x = STAGE_LEFT + slot * (tw + tgap);
            pane.push(h("div", {
              key: "wp-" + option.id,
              attrs: { role: "button", "aria-label": wpLabel(option), tabindex: focused ? "0" : "-1",
                "data-wallpaper-option": option.id },
              style: {
                position: "absolute", left: px(x), top: px(tTop), width: px(innerW), height: px(innerH),
                borderRadius: px(12), overflow: "hidden", backgroundColor: "#000000",
                border: "3px solid " + (focused ? ACCENT : "rgba(255,255,255,0.10)"),
                transform: focused ? "scale(1.06)" : "scale(1)", transformOrigin: "50% 100%",
                zIndex: focused ? 5 : 1,
                transition: "transform 150ms ease-out, opacity 150ms ease-out"
              },
              on: { click: function () { vm.wpIndex = n; vm.activate(); } }
            }, thumb));
            pane.push(text(wpLabel(option), 22, focused ? "#ffffff" : "#c9d4e2", focused ? 600 : 500,
              { position: "absolute", left: px(x), top: px(tTop + th + 18), width: px(tw) }));
            pane.push(text(wpNote(option), 16, "#8fa0b5", 400,
              { position: "absolute", left: px(x), top: px(tTop + th + 50), width: px(tw) }));
          });
          nodes.push(h("div", { key: "ov-wallpaper", attrs: { "data-panel": "wallpaper" }, style: abs(0, panelTop, 1920, 1080 - panelTop - 1, {
            backgroundColor: "#0B0E14", borderTop: "1px solid rgba(255,255,255,0.10)", zIndex: 100
          }) }, pane));
        }

        return h("div", {
          attrs: { id: "deskbox-native" },
          style: { position: "absolute", left: 0, top: 0, width: "100%", height: "100%",
            overflow: "hidden", backgroundColor: "#05080b" }
        }, [
          h("div", { style: {
            position: "absolute", left: 0, top: 0, width: px(1920), height: px(1080),
            transform: "scale(" + scale + ")", transformOrigin: "0 0"
          } }, nodes)
        ]);
      }
    };
  };
  factory.variant = "deskbox-home";
}(typeof self !== "undefined" ? self : this));
