// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef ALVIDAA_NATIVE_APP_INTERFACE_HPP
#define ALVIDAA_NATIVE_APP_INTERFACE_HPP

#include <directfb.h>
#include <string>

// Recovered callback prefix for 55A7KAU / V0000.09.09O.P1015 only.
// This declares an ABI, not a registration implementation or an acknowledgement
// policy. Native dispatchers consume the scalar returns; never use void/no-op
// callbacks or acknowledge work before completing the required resource action.
namespace hs { namespace appmanager {

// Values are deliberately unspecified until their individual meanings are
// verified. The shipped ARM dispatchers pass these reasons as 32-bit scalars.
enum APMSuspendReason_t : int;
enum APMResumeReason_t : int;

class AppInterface {
public:
    virtual ~AppInterface() = default;
    virtual int onRunning(std::string, std::string) = 0;
    virtual int onDestroy(std::string, std::string) = 0;
    virtual int onDestroyEx(std::string, std::string) = 0;
    virtual int onSuspend(std::string, std::string) = 0;
    virtual int onSuspendEx(std::string, std::string) = 0;
    virtual int onResume(std::string, std::string) = 0;
    virtual int onResumeEx(std::string, std::string) = 0;
    virtual int onSTRSuspending(std::string, APMSuspendReason_t) = 0;
    virtual int onSTRSuspend(std::string, APMSuspendReason_t) = 0;
    virtual int onSTRResume(std::string, APMResumeReason_t) = 0;
    virtual int onSTRResuming(std::string, APMResumeReason_t) = 0;
    virtual int onGetFocus() = 0;
    virtual int onLostFocus() = 0;
    virtual int onResourceReady() = 0;
    virtual int onReleaseResource() = 0;
    virtual int onUIAppStatusNotify(std::string, std::string) = 0;
    virtual int notifyAppEventMessage(std::string, std::string, std::string) = 0;
    virtual int onKeyEvent(DFBInputEvent*) = 0;
    virtual std::string getName() = 0;
    virtual int onGetAppStatus(std::string, std::string, std::string) = 0;
    virtual int notifyClientSuspend(std::string) = 0;
    virtual int notifyClientReady(std::string) = 0;
};

static_assert(sizeof(APMSuspendReason_t) == 4, "Native reason width changed");
static_assert(sizeof(APMResumeReason_t) == 4, "Native reason width changed");
static_assert(sizeof(AppInterface) == sizeof(void*), "Unexpected callback base layout");

}} // namespace hs::appmanager
#endif
