# Runtime notes for 65U6KE / V0000.09.62C.Q0924

**Community reported.** The owner observed a 32-bit ARM userland on an
AArch64 kernel. An AArch64 executable returned ENOEXEC. The root filesystem
was read-only and `/var/local` was mounted `noexec`. Common utilities such as
`id`, `uname`, and `timeout` were unavailable.

After mains loss, the boot log's wall clock jumped while network time
was being restored. The owner used system uptime to corroborate the
cold-boot result.

An existing IPv4 blocklist denied a connection to an address the project
associates with account and file-upload traffic. The impact on sign-in and
app downloads was untested.

See the [report](README.md) for the rollback procedure.
