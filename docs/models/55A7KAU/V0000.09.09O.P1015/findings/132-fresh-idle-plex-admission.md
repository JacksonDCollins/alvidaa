# Current Plex trial: fresh-idle admission denied

Candidate010 trial `fmtv-20261117T105949Z` rendered and navigated the real
50-app catalog to Plex at index34, injected step73. It did not establish launch
or owned return. The final preparation snapshot reported sourceName **None**,
appId **launcher**, appStatus **registered**, policy=true, profileProvided=true,
idleAppsStopped=true, generation1/revision0.

The existing NativeService initial admission requires sourceName=dmp. None is
accepted only with a retained, correlated in-process return continuation, which
this fresh process does not have. The guard correctly denied this unqualified
initial state; a previous process's successful return must not fabricate a new
continuation. Lifecycle receipts show preparing → releasing/close-display denied
→ blocked/admission-denied. The outer trial reported Plex trial ownership lost.
This is distinct from the resolved loader ABI failure.

Recovery succeeded: same boot543b59ed-f384-44d1-90cb-b1d397d5d9e3, stock GUI
PID14213/start34530175, lower unchanged, override/stage removed. No verified Plex
submission, activation or return occurred. Do not loosen production admission
or switch sources merely to obtain a passing test. Any fresh-None qualification
must be explicitly bounded and preserve live ownership, policy, immutable profile,
resource checks and correlated app activation/return; production remains gated.

Private receipts remain under server/keys. Public log:
`/tmp/native-current-plex-010.log`. Candidate004's earlier narrow Plex result does
not qualify this current initial state or candidate. Full replacement is open.
