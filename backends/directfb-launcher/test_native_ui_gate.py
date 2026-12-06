"""Owned native OK tokens cannot be replayed across UI/lifecycle transitions."""
import pathlib
import subprocess
import tempfile
import unittest


class NativeUiGateTest(unittest.TestCase):
    def test_gesture_lifetime(self):
        source = r'''
#include "native_ui_gate.hpp"
#include <cassert>
int main() {
 NativeUiGate g;
 assert(!g.select(1,1,0,true));
 auto a=g.observe(1,LAUNCH_SELECT,1,100);
 assert(a && !g.observe(1,LAUNCH_SELECT,1,101));
 assert(g.observe(1,LAUNCH_SELECT,0,110)>a);
 assert(g.select(1,a,120,true));
 assert(!g.select(1,a,121,true));
 a=g.observe(1,LAUNCH_SELECT,1,200);
 assert(!g.select(1,a,1701,true));
 g.invalidate();a=g.observe(2,LAUNCH_SELECT,1,2000);
 assert(!g.select(1,a,2001,true));
 assert(!g.select(2,a,2002,true));
 g.invalidate();a=g.observe(2,LAUNCH_SELECT,1,3000);
 assert(!g.select(2,a,3001,false));
 assert(!g.select(2,a,3002,true));
 g.invalidate();a=g.observe(2,LAUNCH_SELECT,1,4000);
 g.observe(2,LAUNCH_RIGHT,1,4001);
 assert(!g.select(2,a,4002,true));
 g.invalidate();a=g.observe(3,LAUNCH_SELECT,1,5000);
 assert(!g.select(3,a,4999,true));
 assert(!g.observe(3,99,1,5001));assert(!g.observe(3,LAUNCH_UP,2,5001));
 g.invalidate();assert(!g.select(3,a,5002,true));
 // Physical app hotkey tokens share the same single-use, generation and expiry bounds.
 auto h=g.observe_hotkey(4,6000);assert(h);
 assert(g.select(4,h,6100,true));assert(!g.select(4,h,6101,true));
 h=g.observe_hotkey(4,7000);assert(!g.select(4,h,8501,true));
 h=g.observe_hotkey(4,9000);assert(!g.select(3,h,9001,true));assert(!g.select(4,h,9002,true));
 h=g.observe_hotkey(4,9500);g.observe(4,LAUNCH_RIGHT,1,9501);assert(!g.select(4,h,9502,true));
 h=g.observe_hotkey(4,9600);g.invalidate();assert(!g.select(4,h,9601,true));
}
'''
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            cpp = root / "gate.cpp"
            cpp.write_text(source)
            binary = root / "gate"
            subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            "-I", str(pathlib.Path(__file__).parent), str(cpp), "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True, timeout=5)
