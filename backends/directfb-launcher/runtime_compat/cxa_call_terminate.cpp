// Adapted from GCC 15.3 libsupc++/eh_call.cc and eh_terminate.cc.
// Copyright (C) 2001-2025 Free Software Foundation, Inc.
// SPDX-License-Identifier: GPL-3.0-or-later WITH GCC-exception-3.1
// See COPYING3 and COPYING.RUNTIME in the matching GCC source tree.
#include "unwind-cxx.h"
#include <cstdlib>

// Build with the matching GNU libsupc++ include directory (see README.md).
// Use GNU's architecture-specific exception layout, not guessed ARM offsets.
// Only this missing entry point is supplied; exception state and handlers stay
// owned by the TV's shared libstdc++. No second runtime is linked.
extern "C" void __cxa_call_terminate(void* pointer) noexcept
{
    using namespace __cxxabiv1;
    auto* exception = static_cast<_Unwind_Exception*>(pointer);
    if (exception) {
        __cxa_begin_catch(exception);
        if (__is_gxx_exception_class(exception->exception_class)) {
            const auto handler = __get_exception_header_from_ue(exception)->terminateHandler;
            // Equivalent to GNU's private __terminate, which the TV does not
            // export. A returning or throwing handler must abort, not escape.
            try {
                handler();
            } catch (...) {
                std::abort();
            }
            std::abort();
        }
    }
    std::terminate();
}
