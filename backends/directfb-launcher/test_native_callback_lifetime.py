"""Host-only regression for the actual entry callback-publication functions."""
from pathlib import Path
import subprocess
import tempfile
import unittest


class CallbackLifetime(unittest.TestCase):
    def test_retirement_drains_reader_before_destruction(self):
        source = Path(__file__).with_name('native_replacement.cpp').read_text()
        start = source.index('static std::mutex callback_model_mutex;')
        end = source.index('static_assert(sizeof(void*)', start)
        shutdown = source[source.index('report("shutdown-starting")'):]
        self.assertLess(shutdown.index('publish_callback_model(nullptr);'),
                        shutdown.index('service_owner.reset();'))
        fixture = r'''
#include <atomic>
#include <cassert>
#include <chrono>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
std::promise<void> entered, release_reader;
std::shared_future<void> released = release_reader.get_future().share();
std::atomic<bool> active(false), destroyed(false);
struct NativeModelService {
    std::string callback_identity() {
        active=true; entered.set_value(); released.wait(); active=false;
        assert(!destroyed); return "owned";
    }
    ~NativeModelService() { assert(!active); destroyed=true; }
};
'''
        fixture += source[start:end]
        fixture += r'''
int main() {
    std::unique_ptr<NativeModelService> owner(new NativeModelService);
    publish_callback_model(owner.get());
    auto reader=std::async(std::launch::async, []{return profile_callback_identity();});
    entered.get_future().wait();
    std::promise<void> retiring;
    auto teardown=std::async(std::launch::async, [&]{
        retiring.set_value(); publish_callback_model(nullptr); owner.reset();
    });
    retiring.get_future().wait();
    assert(teardown.wait_for(std::chrono::milliseconds(50))==std::future_status::timeout);
    assert(!destroyed);
    release_reader.set_value();
    assert(reader.get()=="owned"); teardown.get();
    assert(destroyed);
    for(int i=0;i<1000;++i) assert(profile_callback_identity().empty());
}
'''
        with tempfile.TemporaryDirectory(prefix='native-callback-lifetime-') as tmp:
            cpp = Path(tmp) / 'test.cpp'
            binary = Path(tmp) / 'test'
            cpp.write_text(fixture)
            subprocess.run(['g++', '-std=c++11', '-Wall', '-Wextra', '-Werror',
                            '-pthread', str(cpp), '-o', str(binary)], check=True,
                           capture_output=True, timeout=30)
            subprocess.run([str(binary)], check=True, timeout=5)


if __name__ == '__main__':
    unittest.main()
