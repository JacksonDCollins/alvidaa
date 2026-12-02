# 02 — FaaS `require` execution as uid 314

**Label:** verified on the unit (2026-11-29). This is the exec primitive the
build was missing.

## The route

`phoenix.server.js` handles `POST /faas/<name>`:

- it builds `cmd.path` from the URL path, replacing the `/faas` prefix with
  `.` (`/faas/<name>` → `./<name>`);
- `faas/faas.js` runs `require(cmd.path)` in the FaaS child process and calls
  the exported function (if any) with the JSON body;
- the FaaS child is spawned by phoenix, so it runs as **uid 314**
  (`UhisPhoenix`), with the phoenix environment and `child_process` available.

The require base is the directory of `faas/faas.js`, `/APPS/phoenix/faas`
(the FaaS child's cwd is `/APPS/phoenix`, so the module path is resolved
relative to the `faas/` directory, not the cwd). That directory is writable by uid 314 (findings/01), and
a page can stage a file there with `hiutils.fileWrite` mode 6. No directory
creation is needed: the base directory already exists.

## What was observed

A minimal module was staged in `/APPS/phoenix/faas` and invoked with an empty
JSON body. The module's top-level code ran and returned:

```json
{"uid":314,"gid":314,"cwd":"/APPS/phoenix",
 "execPath":"/opt/nodejs/bin/phoenix",
 "id":"uid=314(UhisPhoenix) gid=314(UGhisPhoenix)
       groups=516,607,701,702,712,713,762,902,904,908,924"}
```

It also performed, as uid 314:

- `fs.mkdirSync('/var/local/...')` and `fs.rmSync(...)` — the directory
  primitive the PFM lane needed;
- `child_process.execSync('busybox id')` — arbitrary process execution as 314.

The module was deleted after the probe (via the delete primitive below); the
readback was `ENOENT`.

## Corollaries on the same surface

- **`POST /faas/fetch/fetchfile`** writes an arbitrary path as uid 314
  (`fs.createWriteStream`). On a failed fetch it calls `fs.unlink(directory)`,
  which is a **delete primitive** for uid 314 — this is what made the probes
  reversible.
- **`POST /faas/fetch/fetchresponse`** is a general SSRF (GET/POST with custom
  headers) as uid 314.

## Limits

- The primitive yields **uid 314, not root**. It is the *entry* primitive; root
  comes only from the boot hook (findings/03).
- The FaaS child is killed after the request timeout (`taskDelay`). A process
  that must survive has to be spawned detached; a module that returns no value
  produces no HTTP response.
- The writable base is firmware-specific. On this build it is
  `/APPS/phoenix/faas`; the `service/` sibling is **not** writable (EACCES), so
  the `/service/` require route is not usable for staging.
- `--jitless` is set on phoenix; the primitive is ordinary Node execution, not
  a JIT bug.

## Why this matters for the next build

The property to look for is: **a callable FaaS/service route whose `require`
base is writable by the service uid**. Where that holds, a page-only bug
becomes arbitrary code execution in the service context — which is exactly the
missing step for boot-hook chains on builds where the browser bridge cannot
create directories or symlinks.
