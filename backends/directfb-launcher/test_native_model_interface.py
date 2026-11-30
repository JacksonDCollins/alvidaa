"""Host declaration/observer checks; not evidence of firmware action acceptance."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
FIXTURE = r'''
#include "native_model_check.hpp"
#include <cassert>
#include <type_traits>
static_assert(std::is_same<decltype(&lomodelapi::ObserverNumericInt64::changed),
 void (lomodelapi::ObserverNumericInt64::*)(long long)>::value, "64-bit callback signature");
static_assert(std::is_same<decltype(&lomodelapi::ObserverString::changed),
 void (lomodelapi::ObserverString::*)(const std::string&)>::value, "string callback signature");
int main(){
 lomodelapi::Argument a(2,"42");
 assert(a.index==2&&a.reserved_type==0&&a.reserved_flags==0&&a.value=="42");
 ModelCheckString value;assert(!value.matches("ready"));
 value.changed("ready");assert(value.matches("ready"));assert(!value.matches("stale"));
 value.changed("new");assert(!value.matches("ready"));assert(value.matches("new"));
 value.invalidated();assert(!value.matches("new"));
 ModelCheckString oversized;oversized.changed(std::string(4097,'x'));
 oversized.changed("small");assert(!oversized.matches("small"));
 ModelCheckInt64 numeric;numeric.changed(1LL<<40);numeric.invalidated();
}
'''


class NativeModelInterfaceTests(unittest.TestCase):
    def test_callback_declarations_and_observation_guards(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('C++ compiler required')
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / 'test.cpp'
            binary = Path(directory) / 'test'
            source.write_text(FIXTURE)
            result = subprocess.run([compiler, '-std=c++11', '-Wall', '-Wextra',
                                     '-Werror', '-Wno-unused-function', '-pthread',
                                     '-I' + str(HERE), str(source), '-ldl', '-o', str(binary)],
                                    capture_output=True, text=True, timeout=30)
            self.assertEqual(result.returncode, 0, result.stderr)
            subprocess.run([str(binary)], check=True, timeout=5)
