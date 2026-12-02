# How stock launches native apps (static research, 2026-11-18)

Read-only research by a subagent from the saved stock launcher script and SDK.
Nothing here was run on the TV. Byte offsets refer to
`firmware/55a7kau-09.09o/directfb-launcher/native-sdk-routing-001/engine-537.js`
and `firmware/55a7kau-09.09o/native-offline-contracts/sdk.js`. TV results are in
finding 144.

Status: IN PROGRESS (appended incrementally)

## Outline
1. Dispatch (browser vs native families)
2. Per-family launch request
3. Started/foreground/stopped state + Home/Back/Exit
4. Architecture differences
5. Ranked recommendation + one-look TV facts
6. Unknowns

## Notes (raw, appended as found)

### Dispatch found: engine-537.js byte 66483 `async function At(e)` (app start)
- Pre-check: `n=await st(e)` (interceptor chain); errorCode -> abort.
- Builds common `a={name:t.name,id:t.appId,from:t.startMethod,url:t.url,reloadTV,startReason,AppConfigs,multiviewMsg,appLogreport,Packaged,extra_option}`; `a.issuer=pt(t.startMethod)`; sets currentAMState=STARTING, `m.lockAllKeys("app_start")`.
- `switch(t.appId)` (dispatch is by ID constant only, not by appType):
  - o.NETFLIX: be(); new $e(a)
  - o.YOUTUBE: be(); re(c.YOUTUBE); new ze(a)
  - o.YOUTUBE_KIDS / o.YOUTUBE_TV / o.GOOGLE_PLAY_MOVIES: new ze(a)   (same Cobalt class as YouTube, no be()/re())
  - o.AMAZON_PRIMEVIDEO: new Je(a)
  - o.VUDU_HD_MOVIES: new qe(a)
  - o.EPOS: new Qe(a)
  - o.FACTORY: new et(a)
  - o.TV_BROWSER: Le(); re("browser"); a.extraInfo=t.extraInfo; new tt(a)
  - o.FREEVEE: new ct(a)
  - o.AMAZON_APL: new ut(a)
  - o.YEELIGHT: new Et(a)
  - default: Le(); re("browser"); a.storeType=t.storeType; a.extraInfo=t.extraInfo; new ot(a)   (browser family)
  - then `s.start(a)`, report "001001".

### Constants (engine-537.js byte ~569, `const o={DEFAULT:"-1",...}`)
NETFLIX "1", AMAZON_PRIMEVIDEO "2", YOUTUBE "3", VUDU_HD_MOVIES "4", TV_BROWSER "16", ANYVIEW_CAST "34", YOUTUBE_KIDS "38", PLEX "42", MEDIA "44", SEARCH_NOW "165", GOOGLE_PLAY_MOVIES "188", EPOS "190", YOUTUBE_TV "193", LAUNCHER "206", ALLINPUTS "364", SETTING "365", MOREAPPS "369", VOICE_TVS "370", TVS_NOTIFICATION "391", TVS_SEARCH "1724", FREEVEE "2105", YEELIGHT "2359", FACTORY "factory", AMAZON_APL "amazonApl".

### Family builders — ALL end in `a.appC.sendCMD(t)` (same transport as browser class)
- $e Netflix @55403: {id:e.id, name:c.NETFLIX, pid:Be(e.from), appType:p.NATIVETYPE, url:e.url, type:<from-method map: REMOTECONTROL->"remote", DIALSERVER->"dial", FTE->"Easy_signup", BYSETTING->"Easy_signup_reminder", STARTUP->"hotkey", BYGOOGLEASSISTANT->"google_assistant", MENU->"allapps", NOVA->"nova", voice*->"alexa_voice", else "">, reloadTV:"1", appLogreport, issuer:"", multiviewMsg, Packaged, extra_option}. If !type && url && url!=="netflix" -> url="deeplink:"+url; if !type && url.lower()=="netflix" -> url="". Then je(e) (bootup-log report only when from===STARTUP).
- ze Cobalt/YouTube @56497 (ids 3, 38, 193, 188): {id, name:Xe({appId}).appName (table Ze @~54500: 3->c.YOUTUBE, 38->c.YOUTUBEKIDS, 193->c.YOUTUBETV; 188 NOT in Ze -> name undefined!), pid:Be(from), appType:NATIVETYPE, url, type, reloadTV:"1", appLogreport, issuer:"", multiviewMsg, Packaged, extra_option}.
  - launch type s from method map (DIALSERVER dial, BYSEARCH search, voice* voice, MAINMENU menu, REMOTECONTROL remote, BYVIDAAFREE/SPORTS_APP menu, STARTUP remote, LAUNCHER_* "launcher"; default "menu").
  - url string l = "source:youtube\r\nlaunch:"+s+"\r\n" + ("url:" if url lacks "url:") + A, where A = url(+?/&launch=s) or "?launch="+s when url empty or == c.YOUTUBE; E="" if url already contains "source:youtube".
  - ONLY for id "3": t.type=s, t.url=l. For 38/193/188: t.type = map(REMOTECONTROL remote, DIALSERVER dial, STARTUP hotkey, BYSEARCH searchnow, else ""), t.url = e.url unchanged (the l string is discarded).
- Je Amazon Prime @58775: {id, name:c.AMAZON, pid:Be(from), appType:NATIVETYPE, url:e.url, type:(remote/dial/hotkey/searchnow or ""), reloadTV:"1", appLogreport, issuer:"", multiviewMsg, Packaged, extra_option}.
- qe Vudu @59342: url rewritten to "movieid="+<last all-digit path segment of e.url> (note: crashes if e.url undefined -> e.url.split), name:c.VUDU, appType NATIVETYPE, type map as Amazon, reloadTV "1"; no issuer field.
- Qe EPOS 190 @60038: url kept only if contains "http" or "file://" else ""; name:"cobalt", type:"hisense", appType NATIVETYPE, reloadTV "1".
- et FACTORY: name "factory_lite", url:"", param:e.url (not relevant).
- tt TV_BROWSER 16 @60776: {id, name:e.appName?lower:"browser" (e.appName never set in `a` -> "browser"), pid:Be(from), appType:p.BROWSERTYPE, url: e.url unless empty/==c.THIRDPARTY -> "" (or google.rs for brand ozo), type:"hibrowser", reloadTV:e.reloadTV, resolution:"1080P", reason:Pe.UISTARTAPP, appLogreport, option:{resolution:"1080P", startby:"" ("art"/"vvs" for some methods), AppConfigs, extraInfo, appStartTime:Date.now(), grayURL:xe() (= a.webapp.getTvBrowserUiCanary()?.serviceUrl || "")}, multiviewMsg, Packaged, extra_option}; storeType>=200 -> appType=p.TVSAPPTYPE.
- ct FREEVEE @65310: {id, name:c.FREEVEE, pid:Be(from), appType:NATIVETYPE, url:e.url, type:(remote/dial/hotkey/searchnow or ""), appLogreport, reloadTV:"1", multiviewMsg, Packaged, extra_option} (no issuer).
- ut AMAZON_APL: name "amazonApl", type "apl" (n/a).
- Et YEELIGHT 2359 @66138: url only if http/file:// else ""; name:"ambilight", appType NATIVETYPE, type:"hisense", appLogreport, reloadTV:"1", multiviewMsg, Packaged, extra_option.
- ot BROWSER default @61718 (what we already replicate): name e.appName?..:"browser" -> "browser", appType BROWSERTYPE, type by storeType map (98 store/720P, 99 store/1080P, 100 hibrowser/1080P, 95 opera, 97 hbbtv, 101 oppapp, 102 googleassistant, 93 netrange; default store/720P), reason Pe.UISTARTAPP (BYINPUT -> UISTARTVIRTUALAPP; e.startReason overrides), option{resolution,startby,AppConfigs,appStartTime,grayURL,extraInfo,preload:0}, issuer:"", isGameApp (AppConfigs.isGameApplication), ExitBy, storeType>=200 -> TVSAPPTYPE.

### System IDs: `function it(e)` @~63990 (separate path, called before At? see below)
- IDs [SEARCH_NOW 165, ALLINPUTS 364, SETTING 365, VOICE_TVS 370, MEDIA 44, ANYVIEW_CAST 34, LAUNCHER 206, MOREAPPS 369, TVS_SEARCH 1724, TVS_NOTIFICATION 391].
- appType = p.LOCALTYPE, except [364,365,1724,391] -> p.TVSAPPTYPE.
- payload r={id:e.appId, name:e.name?lower:"UIapp", pid:Be(e.startMethod), appType, url:e.url, type:"", reloadTV:"1", issuer:pt(e.startMethod), reason:Pe.UISTARTAPP}; if e.extraInfo -> url=stringifyPath(extraInfo) (query stringified, "&vk=T" kept); else MEDIA 44 -> url "/HiMedia?vk=T", ANYVIEW_CAST 34 -> "/Miracast?vk=T" (only when pt(startMethod) non-empty, i.e. MAINMENU/MENU/BYSEARCH/BYALEXVOICE/LAUNCHER_*). M(e,!1); a.appC.sendCMD(r); return true.
- These are UI pages inside hisenseUI (url is an in-app route like /HiMedia), i.e. stock hisenseUI ITSELF is the "app" (pid 206 = LAUNCHER). Without hisenseUI running these have no renderer -> not launchable by our launcher in a meaningful way (high confidence, inference).
- pt(startMethod) = issuer: MAINMENU "14", MENU "17", BYSEARCH "18", BYALEXVOICE "9", LAUNCHER_* "14", else "".
- `it` is exported as `oi` and surfaced as `startTVSApp: le.oi` (engine-537.js @93112). It is a separate API, not a branch inside At(); system IDs never reach the family switch.

### Transport (certain): sdk.js @504755 `appC.sendCMD(e)`
`e.reason ||= Ks.SOURCE_SWITCH_REASON_UI_START_APP (=4); e.starttime = getLinuxUpTime()*1000; args=[Date.now(), e.reason, JSON.stringify(e)]; Ys(args)` -> sdk.js @446942 `Ys`: timeshift guard, then `modeljs.invoke("kilby.sl2.action.source.switch", args)`.
NOTE: reason is the NUMBER 4 in stock (Ks...=4); native families never set `reason`, so they get 4; browser/TVS set Pe.UISTARTAPP (verify equals 4). Our launcher sends "4" (string) per task brief — check hpp.
=> Every native family uses the SAME action and arg vector as our browser launch; only the JSON payload differs. (high confidence)

### Name constants c (engine-537.js @~9005)
c.NETFLIX "netflix", c.AMAZON "amazon", c.VUDU "vudu", c.YOUTUBE "youtube", c.YOUTUBEKIDS "youtube_kids", c.YOUTUBETV "youtube_tv", c.GOOGLEPLAYMOVIE "google_play_movies" (NOT used by ze/Ze), c.TVBROWSER "tvbrowser", c.THIRDPARTY "browser", c.FREEVEE "freevee", c.YEE_LIGHT "ambilight", c.EPOS "epos" (but Qe sends literal "cobalt").
p = {NATIVETYPE:"nativeType", BROWSERTYPE:"browserType", LOCALTYPE:"uiAppType", BACKGROUNDTYPE:"bgAppType", OTTCHANNELTYPE:"ottChannelType", TVSAPPTYPE:"tvsAppType"}.
Be(from) pid map @50319: BYAPP "164", SPORTS_APP "186", BYVIDAAFREE "184", ART "185", BYSEARCH "165", MAINMENU/MENU/LAUNCHER_* "206", FVP "169", EMANUAL "166", ... (launcher bar = "206", same as our browser launch).

### Pre-builder helpers (certain)
- re(x) @32347: `function re(e){ae=e}` — only stores a module-local "appType" string (read by se()). No model call. At() calls re("") first, then re("youtube") for id 3, re("browser") for TV Browser/default.
- Le() @37980: `function Le(){r.info("platform","9602")}` — log only.
- be() @~48300 (Netflix and YouTube 3): first-launch side effect only: skips EU regions; if localStorage youtubeStatus!="started" sets it, and once (hasSetWakebyNet) calls a.network.setNetworkWakeByWifi(1)/setNetworkWakeByLan(1) + toasts. NOT needed to launch. Our launcher can skip it (high confidence).
- So for Netflix/YouTube nothing else precedes sendCMD except At()'s `m.lockAllKeys("app_start")` + state STARTING (UI-local).

### Full minimal payloads for a launcher-bar start (from = launcher bar method; pid Be(from)="206"; issuer field "" literal in builder)
Values derived assuming startMethod is a LAUNCHER_* method (type map default). `reason` absent -> sendCMD sets 4; `starttime` added by sendCMD = getLinuxUpTime()*1000.
- Netflix id "1": {"id":"1","name":"netflix","pid":"206","appType":"nativeType","url":"","type":"","reloadTV":"1","appLogreport":<rec>,"issuer":"","multiviewMsg":undefined,"Packaged":<rec.Packaged>,"extra_option":<rec>,"reason":4,"starttime":N}. Note LAUNCHER_* is NOT in Netflix's type map -> type ""; then url: if rec url non-empty and !="netflix" -> "deeplink:"+url; if =="netflix" -> "". (stock MENU (all-apps) gives type "allapps").
- YouTube id "3": type s="launcher" (LAUNCHER_* -> "launcher"); with empty url or url=="youtube": url = "source:youtube\r\nlaunch:launcher\r\nurl:?launch=launcher"; name "youtube" (from Ze table); type "launcher".
- YouTube Kids 38 / YouTube TV 193: name "youtube_kids"/"youtube_tv", type "" (LAUNCHER_* not in short map), url = record url untouched.
- Google Play Movies 188: name = undefined (Ze lacks 188) -> key dropped by JSON.stringify; type ""; url record. (medium: likely dead app on this FW.)
- Prime 2: name "amazon", type "", url record, issuer "".
- Freevee 2105: name "freevee", type "", url record, no issuer.
- Vudu 4: name "vudu", url "movieid=" (+digits), type "". Requires e.url defined.
- EPOS 190: name "cobalt", type "hisense", url only if http/file.
- Yeelight 2359: name "ambilight", type "hisense".
- TV Browser 16: browser-class like ours but type "hibrowser", resolution "1080P", option without preload, appType browserType.
Values "<rec>" = fields of the stock app record (appLogreport, Packaged, extra_option) — copied verbatim; whether launch fails without them is UNKNOWN (our browser launch presumably already passes them or omits them successfully).

## 3. Started / stopped state (engine-537.js)
- Listeners @~54400: `a.apmMessage.on(MESSAGE_NAME.BROWSER, De)`, `.on(NATIVEAPP, Ye)`, `.on(APM, ve)`; MESSAGE_NAME = {BROWSER:"browser", NATIVEAPP:"nativeAPP", APM:"apm", ...} (sdk.js).
- Ye @47655 (native channel): only type "AppStatus"; ignores source=="browser"; else Ke("nativeAPP", e).
- Ke @38287 status switch on e.status (pe @~32400: readystart, started, resumed, stopped, paused, start_ok_timeout, start_fail_timeout, stop_timeout, duplicate_start, epos_exit):
  - READYSTART: emits o2n apc-status-ready-start, IsAppOn=true, unlockAllKeys.
  - STARTED/RESUMED/STARTOKTIMEOUT/DUPLICATE_START: emit apc-status-started; currentAppID = Xe({appName:e.source}).appId (Ze table: netflix->1, amazon->2, youtube->3, vudu->4, tvbrowser->16, youtube_kids->38, youtube_tv->193, freevee->2105, cobalt->190, ambilight->2359); state STARTED.
  - STOPPED/PAUSED/STOPTIMEOUT/STARTFAILTIMEOUT: id = e.subAppId || Xe({appName:e.source}).appId; ignored unless == currentAppID; IsAppOn=false, STOPPED; then UI back/pop. PAUSED for youtube/netflix sets "running on background" flags (V(true)/b(true)) — they suspend, not exit.
- So for natives the app's identity arrives as the APM AppStatus message `source` = the family name ("netflix", "youtube", "youtube_kids", "youtube_tv", "amazon", "freevee", "vudu", "cobalt", "ambilight"), not "browser". Expected: YouTube source "youtube" (high, from Ze table), Netflix source "netflix" (high). Whether the TV's model key that our native_service.cjs reads (sourceName) reports these same strings: medium-high (Ze is designed to map the incoming source to id) — needs one TV look.
- Netflix/YouTube PAUSED = backgrounded (stock keeps process; "RunningOnBackForNetflix").

## 3b. Exit (engine-537.js)
- No per-family stop/exit request exists in the engine: no exitApp/stopApp call for natives (grep: "stopApp" only in sdk.js TVS module `stopApp:Dp`, unrelated). Builders have no stop method.
- Stock leaves an app by switching source: `function ye(e,t)` (exported fz = `setLastSourceWithPysical`, @93112 export list): `o={ExitBy:"",startAppFrom:t}`; if Ce("LiveTV") -> ExitBy "exitKey" and `a.source.sourceSwitch([Date.now(), Pe.SWITCHSOURCE, e, "1", JSON.stringify(o)])`. This is family-agnostic and is exactly what our browser exit sends ([ts,9,<input>,"1",{ExitBy:"exitKey",startAppFrom:"201"}]) — so our owned exit should work unchanged for natives (medium-high: transport identical; whether the native app process honours source switch rather than PAUSED-backgrounding is a TV fact).
- Returning to the launcher page: stock starts LAUNCHER (id 206) via a LOCALTYPE payload `{name,id,pid,appType:"uiAppType",url:"",type:"",reloadTV:"1",reason,ExitBy:""("exitKey" if Ce(206)),extra_option:{show_in_recent:false}}` — not applicable to us (we are the launcher).
- Home/Back inside a native app: keys go to the foreground app process (Cobalt/Netflix handle Back themselves; app exit -> APM AppStatus "stopped" (or "paused" for netflix/youtube backgrounding) -> Ke() pops app-page). Stock does not send a request on Back. (medium; based on Ke handling, key routing not visible in JS.)

## 4. What changes for our architecture
- Transport: nothing changes. native_model_service.hpp launch() already sends [ts,"4"/4,payload] to kilby.sl2.action.source.switch; natives only need a different payload. (high)
- Payload: native_browser_profile.hpp launch_payload() hardcodes name "browser"/appType "browserType"/option{...}. A native needs {"id","name":<family>,"pid":"206","appType":"nativeType","url","type","reloadTV":"1","issuer":"","reason":4,"starttime"} with NO option/resolution/isGameApp/ExitBy. (high, from $e/ze builders)
- Activation: native_service.cjs already compares `value.sourceName === this.sourceName`, and createAppProfile (native_app_profile.cjs:32) sets sourceName:'browser'. For natives the expected sourceName is presumably the family name ("youtube", "netflix") — the source string in APM AppStatus that Ke() maps through Ze. Whether the model key native_service reads (current sessionId/sourceName metadata) carries the same string: NEEDS TV LOOK (medium).
- Graphics release: browser apps render through the browser process; natives (Cobalt as user UhisYout, Netflix as user netflix — tv-listing.txt lines 27, 42) are separate DirectFB/EGL clients too, so the same "release graphics before launch, resume after return" design applies; whether they need exclusive layer access like the browser does is UNKNOWN (likely yes, medium).
- Backgrounding: Netflix/YouTube may report "paused" instead of "stopped" on exit (Ke treats PAUSED as stop + sets run-on-background). Our return detection must accept paused (or our owned exit source switch) for these two. (medium-high)
- Note native_app_profile.cjs:15 NON_BROWSER_IDS already lists exactly the At()/it() non-default IDs — matches the engine (verified: switch list + it() list).

## 5. Ranked recommendation
1. YouTube (id 3) first. Cobalt is installed (.cobalt_storage, /opt/font/Cobalt_fonts, "youtube" in listing), payload is fully constant from a launcher bar: {"id":"3","name":"youtube","pid":"206","appType":"nativeType","url":"source:youtube\r\nlaunch:launcher\r\nurl:?launch=launcher","type":"launcher","reloadTV":"1","issuer":"","reason":4,"starttime":<uptime ms>} (appLogreport/multiviewMsg/Packaged/extra_option omitted = undefined in stock when the record lacks them; check record). No per-device secret, no be() needed.
2. Netflix (id 1): payload {"id":"1","name":"netflix","pid":"206","appType":"nativeType","url":"","type":"","reloadTV":"1","issuer":"","reason":4,"starttime":..} (stock all-apps MENU path uses type "allapps"; launcher-bar path type ""). ESN/token are handled by the Netflix process itself, not passed by hisenseUI (high: $e passes none).
3. Prime (2) / Freevee (2105): same shape, name "amazon"/"freevee", type "", url "" (presence of the Prime binary "primevideopear" in listing; Freevee unknown).
4. YouTube Kids/TV (38/193): same ze shape but type "" and url = record url (likely Cobalt with a different URL in the record; verify record url).
Skip: Vudu (US-only, url parser crashes on empty url), 188 (name undefined in stock = dead), EPOS 190, Yeelight 2359, TV Browser 16 (browser-class, could be added to existing browser path with type "hibrowser" / 1080P / no preload), and all system IDs (it(): uiAppType/tvsAppType pages rendered BY hisenseUI itself, e.g. MEDIA -> "/HiMedia?vk=T"; nothing to launch without stock UI).
Minimal change:
 - native_browser_profile.hpp: add a `native_launch_payload(appId,name,url,type,timestamp?,starttime)` emitting the native shape (keep launch_payload untouched).
 - native_model_service.hpp launch() (~line 427): choose native payload for an allowlisted native id.
 - native_app_profile.cjs: a separate native allowlist (start with {'3'}) carved out of NON_BROWSER_IDS, profile sourceName per family ('youtube').
 - native_service.cjs: no logic change if sourceName is profile-driven (it is, line 37); possibly accept paused/stopped return path.

## 5b. One read-only TV look needed (no launch required for 1-3)
1. While stock (or via a manual YouTube start) runs YouTube: read the same current-source metadata native_service reads (sessionId/sourceName) — confirm sourceName == "youtube" (and "netflix").
2. App record fields from the TV's own AllAppsData for ids 1,2,3,38,193,2105: url, Packaged, appLogreport, extra_option, storeType (catalog snapshot path not located in this session).
3. Confirm `Pe.UISTARTAPP` value (=4 expected) — grep `Pe={` region in engine-537.js (my bounded grep returned empty because Pe is built via enum IIFE).
4. Which startMethod the stock launcher bar uses for tiles (LAUNCHER_NAVIGATIONBAR vs MENU) — determines type "launcher" vs Netflix "allapps"; findings 138 may already record the captured stock browser payload pid/issuer.
5. Observe AppStatus on exit of YouTube/Netflix: "stopped" vs "paused".

## 6. Unknowns (confidence)
- sourceName string reported by the model for natives: expected family name, medium.
- Whether omitting appLogreport/Packaged/extra_option breaks native start: unknown, low-medium risk (stock passes undefined for most).
- Whether natives need graphics release like browser: likely, medium.
- Netflix/YouTube exit reporting paused vs stopped and whether our source-switch exit stops or backgrounds them: unknown.
- Key routing for Home/Back while native foreground (not visible in JS): unknown.
- Google Play Movies 188: stock sends no name; presumably unsupported, medium.
- Did not inspect systemserver/libcobalt strings (time budget).
Status: DONE (time budget reached).
