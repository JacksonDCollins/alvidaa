#!/usr/bin/env python3
"""No-TV checks for the native settings write boundary."""
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent


class NativeSettingsTests(unittest.TestCase):
    def test_allowlist_ranges_and_directions(self):
        source = r'''
#include "native_settings.hpp"
#include <cassert>
#include <climits>
int main() {
    int value=123;
    assert(native_settings::next(0,13,0,100,1,value) && value==14);
    assert(native_settings::next(0,100,0,100,1,value) && value==100);
    assert(native_settings::next(0,0,0,100,-1,value) && value==0);
    assert(native_settings::next(1,0,0,1,-1,value) && value==1);
    assert(native_settings::next(1,1,0,1,1,value) && value==0);
    assert(native_settings::next(2,-50,-50,50,-1,value) && value==-50);
    assert(!native_settings::next(99,0,0,100,1,value));
    assert(!native_settings::next(0,0,0,100,0,value));
    assert(!native_settings::next(0,0,0,100,2,value));
    assert(!native_settings::next(0,-1,0,100,1,value));
    assert(!native_settings::next(0,101,0,100,1,value));
    assert(!native_settings::next(0,0,-1,100,1,value));
    assert(!native_settings::next(0,0,0,101,1,value));
    assert(!native_settings::next(0,INT_MAX,0,INT_MAX,1,value));
    assert(!native_settings::next(0,0,100,0,1,value));
    assert(native_settings::next(0,20,10,20,1,value) && value==20);
}
'''
        with tempfile.TemporaryDirectory(prefix='.alvidaa-settings-test-', dir=ROOT) as directory:
            cpp = Path(directory) / 'test.cpp'
            binary = Path(directory) / 'test'
            cpp.write_text(source)
            subprocess.run(['g++', '-std=c++11', '-Wall', '-Wextra', '-Werror',
                            '-I', str(ROOT), str(cpp), '-o', str(binary)], check=True)
            subprocess.run([str(binary)], check=True)


if __name__ == '__main__':
    unittest.main()
