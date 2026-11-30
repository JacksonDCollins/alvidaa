// Host-only semantic probes, using the matching GNU libsupc++ headers.
// Each terminating scenario runs in a child process.
#include "unwind-cxx.h"
#include <cstdlib>
#include <cstring>
#include <exception>
#include <unistd.h>

using namespace __cxxabiv1;
static int expected = 0;
static void wrong_handler() { _Exit(90); }
static void saved_handler()
{
    auto exception = std::current_exception();
    if (!exception) _Exit(91);
    try { std::rethrow_exception(exception); }
    catch (int value) { _Exit(value == expected ? 42 : 92); }
    catch (...) { _Exit(93); }
}
static void null_handler() { _Exit(std::current_exception() ? 94 : 43); }
static void foreign_handler() { _Exit(std::current_exception() ? 95 : 44); }
static void returning_handler() {}
static void throwing_handler() { throw 17; }
static void terminate_caught() noexcept
{
    auto* caught = __cxa_get_globals()->caughtExceptions;
    __cxa_call_terminate(&caught->unwindHeader);
}
static void native_exception(bool dependent)
{
    std::set_terminate(saved_handler);
    expected = 123;
    std::exception_ptr captured;
    try { throw expected; }
    catch (...) {
        if (!dependent) {
            std::set_terminate(wrong_handler);
            terminate_caught();
        }
        captured = std::current_exception();
    }
    // Dependent exception snapshots its own throw-time handler.
    try { std::rethrow_exception(captured); }
    catch (...) {
        std::set_terminate(wrong_handler);
        terminate_caught();
    }
}
static void foreign_cleanup(_Unwind_Reason_Code, _Unwind_Exception*) {}
__attribute__((noinline)) static void throw_value() { throw expected; }
static void noexcept_boundary() noexcept { throw_value(); }
struct ThrowDuringCleanup {
    ~ThrowDuringCleanup() noexcept(false) { throw_value(); }
};
int main(int argc, char** argv)
{
    if (argc != 2) return 99;
    const char* mode = argv[1];
    if (!std::strcmp(mode, "native")) native_exception(false);
    if (!std::strcmp(mode, "dependent")) native_exception(true);
    if (!std::strcmp(mode, "null")) {
        std::set_terminate(null_handler);
        __cxa_call_terminate(nullptr);
    }
    if (!std::strcmp(mode, "foreign")) {
        _Unwind_Exception foreign = {};
        foreign.exception_class = 0x464f524549474e00ULL;
        foreign.exception_cleanup = foreign_cleanup;
        std::set_terminate(foreign_handler);
        try { _Unwind_RaiseException(&foreign); }
        catch (...) { __cxa_call_terminate(&foreign); }
    }
    if (!std::strcmp(mode, "returns") || !std::strcmp(mode, "throws")) {
        std::set_terminate(!std::strcmp(mode, "returns") ? returning_handler : throwing_handler);
        try { throw 1; }
        catch (...) { terminate_caught(); }
    }
    if (!std::strcmp(mode, "noexcept") || !std::strcmp(mode, "cleanup")) {
        std::set_terminate(saved_handler);
        expected = 123;
        if (!std::strcmp(mode, "noexcept")) noexcept_boundary();
        try {
            ThrowDuringCleanup cleanup;
            // Only termination is asserted here; the compiler chooses which
            // unwind header to pass when a cleanup throws during unwinding.
            throw expected;
        } catch (...) { return 97; }
    }
    if (!std::strcmp(mode, "ordinary")) {
        try { throw 7; } catch (int value) { return value == 7 ? 0 : 96; }
    }
    return 98;
}
