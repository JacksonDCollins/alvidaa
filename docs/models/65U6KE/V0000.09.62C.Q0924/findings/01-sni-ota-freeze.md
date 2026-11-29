# OTA traffic observations on 65U6KE

**Community reported, 2026-11-29.** On V0000.09.62C.Q0924, the TV resolved
an OTA hostname and completed an IPv4 TCP connection while a FRITZ!OS
per-device domain blacklist for that hostname was active. The firmware
configuration lists DNS over HTTPS for the relevant domain. DoH is a
plausible explanation. The transport used for that specific lookup remains
unconfirmed.

An outbound packet rule using the kernel's `xt_string` matcher counted
traffic carrying the plaintext OTA hostname. A control connection to the same
IPv4 address passed. The OTA rule counter subsequently rose from 19 to 25
without operator traffic to that host. The owner observed the rule again
after a cold boot with reset counters.

A bare TCP connection tests reachability. For a TLS hostname match, the test
needs a ClientHello carrying the hostname and a corresponding rule counter
change. A browser timeout alone leaves the failure mode undetermined.

Coverage was limited to the observed IPv4 traffic. The UDP rule depended on
the tested destination address and may miss traffic if that address changes.
The owner found no `ip6tables` binary. IPv6 OTA traffic was untested.
