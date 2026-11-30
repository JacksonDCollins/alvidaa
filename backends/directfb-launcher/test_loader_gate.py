"""Host ELF constructor, cancellation and process-identity gates; no TV access."""

import json
import os
import select
import shutil
import signal
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent


class LoaderGateTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cc = shutil.which("cc")
        if not cls.cc:
            raise unittest.SkipTest("Host C compiler required")
        cls.directory = tempfile.TemporaryDirectory()
        cls.root = Path(cls.directory.name)
        sources = {
            "fixture.c": r'''
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <unistd.h>
static int initialized;
static void trace(char byte) {
    int fd = open(getenv("TEST_TRACE"), O_WRONLY | O_CREAT | O_APPEND, 0600);
    if (fd < 0 || write(fd, &byte, 1) != 1) _exit(90);
    close(fd);
}
__attribute__((constructor)) static void constructor(void) {
    trace('C');
    if (getenv("TEST_CANCEL_IN_CTOR")) raise(SIGTERM);
    trace('D'); initialized = 1;
}
__attribute__((destructor)) static void destructor(void) { trace('F'); }
int fixture_initialized(void) { return initialized; }
''',
            "main.c": r'''
#include "loader_gate.h"
#include <sys/types.h>
#include <unistd.h>
/* Host fixture only: production source has no root-check bypass macro. */
#ifndef FIXTURE_UID
#define FIXTURE_UID 0
#endif
uid_t __wrap_geteuid(void) { return FIXTURE_UID; }
extern int fixture_initialized(void);
#ifdef TEST_EARLY
extern int fixture_early(void);
#endif
int main(void) {
#ifdef TEST_EARLY
    if (fixture_early() != 1) return 93;
#endif
    if (!alvidaa_loader_enter_main()) return 125;
    return fixture_initialized() == 1 ? 0 : 91;
}
''',
            "ifunc.c": r'''
#define _GNU_SOURCE
#include <signal.h>
#include <unistd.h>
static int answer(void) { return 1; }
static int (*resolve_early(void))(void) {
    sigset_t pending;
    if (raise(SIGTERM) || sigpending(&pending) || sigismember(&pending, SIGTERM) != 1) _exit(92);
    if (write(1, "IFUNC_PENDING\n", 14) != 14) _exit(94);
    return answer;
}
int fixture_early(void) __attribute__((ifunc("resolve_early")));
''',
            "mockuid.c": '#include <sys/types.h>\nuid_t __wrap_geteuid(void) { return 0; }\n',
            "launcher.c": r'''
#define _GNU_SOURCE
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <unistd.h>
int main(int argc, char **argv) {
    if (argc != 4) return 92;
    int a = atoi(argv[2]), b = atoi(argv[3]);
    int x = fcntl(a, F_DUPFD_CLOEXEC, 10), y = fcntl(b, F_DUPFD_CLOEXEC, 10);
    if (x < 0 || y < 0 || dup2(x, 3) < 0 || dup2(y, 4) < 0) return 93;
    close(x); close(y);
    if (a > 4) close(a);
    if (b > 4) close(b);
    sigset_t mask;
    if (sigemptyset(&mask) || sigaddset(&mask, SIGTERM) || sigaddset(&mask, SIGINT) ||
        sigaddset(&mask, SIGHUP)) return 95;
    if (!getenv("TEST_UNMASKED") && sigprocmask(SIG_BLOCK, &mask, NULL)) return 95;
    execl(argv[1], argv[1], (char *)0);
    return 94;
}
''',
        }
        for name, content in sources.items():
            (cls.root / name).write_text(content)
        flags = [cls.cc, "-std=c11", "-Wall", "-Wextra", "-Werror"]
        commands = [
            flags + ["-shared", "-fPIC", str(cls.root / "fixture.c"), "-o", str(cls.root / "libfixture.so")],
            flags + [str(cls.root / "launcher.c"), "-o", str(cls.root / "launcher")],
            flags + ["-Wl,--wrap=geteuid", "-I" + str(HERE), str(HERE / "loader_gate.c"),
                     str(cls.root / "main.c"), "-L" + str(cls.root), "-lfixture",
                     "-Wl,-rpath," + str(cls.root), "-o", str(cls.root / "fixture")],
            flags + ["-Wl,--wrap=geteuid", "-DFIXTURE_UID=311", "-I" + str(HERE),
                     str(HERE / "loader_gate.c"), str(cls.root / "main.c"),
                     "-L" + str(cls.root), "-lfixture", "-Wl,-rpath," + str(cls.root),
                     "-o", str(cls.root / "fixture-gui-user")],
            flags + ["-c", str(HERE / "loader_gate.c"), "-o", str(cls.root / "production.o")],
            flags + ["-Wl,--wrap=geteuid", str(HERE / "loader_exec.c"), str(cls.root / "mockuid.c"),
                     "-o", str(cls.root / "loader-exec")],
            flags + ["-shared", "-fPIC", str(cls.root / "ifunc.c"), "-o", str(cls.root / "libearly.so")],
            flags + ["-Wl,--wrap=geteuid", "-DTEST_EARLY", "-Wl,-z,now", "-I" + str(HERE),
                     str(HERE / "loader_gate.c"), str(cls.root / "main.c"), "-L" + str(cls.root),
                     "-lfixture", "-learly", "-Wl,-rpath," + str(cls.root), "-o", str(cls.root / "fixture-ifunc")],
        ]
        for command in commands:
            result = subprocess.run(command, capture_output=True, text=True, timeout=30)
            if result.returncode:
                raise AssertionError(result.stdout + result.stderr)

        (cls.root / "deny-prepare.c").write_text(r'''
#include <sys/types.h>
uid_t __wrap_geteuid(void) { return 0; }
int alvidaa_loader_prepare_client(void) { return 0; }
extern int fixture_initialized(void);
int main(void) { return fixture_initialized() ? 0 : 91; }
''')
        cc = shutil.which("cc")
        assert cc is not None
        result = subprocess.run([
            cc, str(cls.root / "deny-prepare.c"), str(cls.root / "production.o"),
            "-Wl,--wrap=geteuid", "-L" + str(cls.root), "-lfixture", "-Wl,-rpath," + str(cls.root),
            "-o", str(cls.root / "deny-prepare")], capture_output=True, text=True, timeout=30)
        if result.returncode:
            raise AssertionError(result.stdout + result.stderr)

    @classmethod
    def tearDownClass(cls):
        cls.directory.cleanup()

    def trial(self, permit=b"G", guardian=None, cancel_before=False, cancel_in_ctor=False, unmasked=False,
              fixture="fixture", expect_report=True):
        with tempfile.TemporaryDirectory() as directory:
            trace = Path(directory) / "trace"
            receive, send = os.pipe()
            grant, controller = os.pipe()
            env = {**os.environ, "TEST_TRACE": str(trace),
                   "ALVIDAA_DIRECTFB_GUARDIAN_PID": str(os.getpid()) if guardian is None else guardian}
            env.pop("TEST_CANCEL_IN_CTOR", None)
            env.pop("TEST_UNMASKED", None)
            if unmasked:
                env["TEST_UNMASKED"] = "1"
            if cancel_in_ctor:
                env["TEST_CANCEL_IN_CTOR"] = "1"
            process = subprocess.Popen(
                [str(self.root / "launcher"), str(self.root / fixture), str(send), str(grant)],
                env=env, pass_fds=(send, grant), stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            )
            os.close(send)
            os.close(grant)
            try:
                ready, _, _ = select.select([receive], [], [], 4)
                self.assertTrue(ready, "No startup report or EOF")
                first = os.read(receive, 128)
                self.assertFalse(trace.exists(), "DSO constructor ran before authorization")
                if guardian is not None or unmasked or not expect_report:
                    self.assertEqual(first, b"")
                else:
                    self.assertEqual(first, b"ALVIDAA_LOADER_BEFORE_CTORS\n")
                    if cancel_before:
                        process.send_signal(signal.SIGTERM)
                    elif permit is not None:
                        os.write(controller, permit)
                stdout, stderr = process.communicate(timeout=4)
                self.assertEqual(stdout + stderr, b"")
                tail = os.read(receive, 128)
                content = trace.read_bytes() if trace.exists() else b""
                return process.returncode, content, tail
            finally:
                os.close(controller)
                os.close(receive)
                if process.poll() is None:
                    process.terminate()
                    process.wait(timeout=4)

    def test_client_policy_failure_refuses_before_dso_constructors(self):
        self.assertEqual(self.trial(fixture="deny-prepare"), (125, b"", b""))

    def test_clock_ticks_query_is_graphics_free(self):
        result = subprocess.run([str(self.root / "loader-exec"), "--clock-ticks"],
                                capture_output=True, text=True, timeout=5)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, str(os.sysconf("SC_CLK_TCK")) + "\n")

    def test_unmasked_exec_never_runs_constructor(self):
        self.assertEqual(self.trial(unmasked=True), (125, b"", b""))

    def test_gui_user_cannot_enter_root_trial_even_with_valid_ipc(self):
        # Real preinit gate with masked signals, parent identity and valid pipes.
        # Firmware launches the GUI as UID 311; do not relax the root trial gate
        # to make an unprepared binary-path replacement appear to work.
        self.assertEqual(self.trial(fixture="fixture-gui-user", expect_report=False),
                         (125, b"", b""))

    def test_authorization_precedes_shared_constructor(self):
        self.assertEqual(self.trial(), (0, b"CDF", b"ALVIDAA_LOADER_CTORS_DONE\n"))

    def test_malformed_missing_or_cancelled_permission_never_runs_constructor(self):
        for kwargs in [{"permit": b"N"}, {"permit": None}, {"cancel_before": True}]:
            with self.subTest(kwargs=kwargs):
                self.assertEqual(self.trial(**kwargs), (125, b"", b""))

    def test_invalid_parent_never_runs_constructor(self):
        for guardian in ["", "1", "-2", "bad", "999999999999999999999", " 2"]:
            with self.subTest(guardian=guardian):
                self.assertEqual(self.trial(guardian=guardian), (125, b"", b""))

    def test_cancellation_during_constructor_is_deferred_and_runs_fini(self):
        self.assertEqual(self.trial(cancel_in_ctor=True),
                         (125, b"CDF", b"ALVIDAA_LOADER_CTORS_DONE\n"))

    def test_real_elf_gate_with_node_supervisor(self):
        node = shutil.which("node")
        if not node:
            self.skipTest("Node required for the protocol integration")
        script = r'''
const fs=require('fs'),crypto=require('crypto');
const hash=p=>crypto.createHash('sha256').update(fs.readFileSync(p)).digest('hex');
const {startLoaderSession}=require(process.argv[1]);
(async()=>{
 const session=await startLoaderSession({file:process.argv[2],env:process.env,durationMs:3000,
   executableHash:hash(process.argv[2]),launcherFile:process.argv[3],launcherHash:hash(process.argv[3]),
   arm:async()=>{},record:async()=>{},inspect:pid=>{
     try {const s=fs.readFileSync('/proc/'+pid+'/stat','utf8');
       // UID mock matches the fixture's link-time geteuid mock; no TV access.
       return {pid,startTime:s.slice(s.lastIndexOf(')')+2).trim().split(/\s+/)[19],
         uid:0,sha256:hash('/proc/'+pid+'/exe')};
     }catch{return null;}
   }});
 console.log(JSON.stringify(await session.finished));
})().catch(error=>{console.error(error);process.exitCode=1;});
'''
        for cancel, ifunc in [(False, False), (True, False), (False, True)]:
            with self.subTest(cancel=cancel, ifunc=ifunc), tempfile.TemporaryDirectory() as directory:
                trace = Path(directory) / "trace"
                env = {**os.environ, "TEST_TRACE": str(trace)}
                env.pop("TEST_CANCEL_IN_CTOR", None)
                if cancel:
                    env["TEST_CANCEL_IN_CTOR"] = "1"
                result = subprocess.run(
                    [node, "-e", script, str(HERE / "loader_session.cjs"), str(self.root / ("fixture-ifunc" if ifunc else "fixture")),
                     str(self.root / "loader-exec")],
                    env=env, capture_output=True, text=True, timeout=8,
                )
                self.assertEqual(result.returncode, 0, result.stderr)
                report = json.loads(result.stdout)
                self.assertEqual(report["phase"], "aborted" if cancel or ifunc else "completed")
                self.assertEqual(report["exitCode"], 125 if cancel or ifunc else 0)
                self.assertTrue(report["stopped"])
                if ifunc:
                    self.assertIn("IFUNC_PENDING", result.stdout)
                    self.assertFalse(trace.exists(), "constructor ran after preinit cancellation")
                else:
                    self.assertEqual(trace.read_bytes(), b"CDF")


if __name__ == "__main__":
    unittest.main()
