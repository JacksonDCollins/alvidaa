/* GPL-2.0-or-later */
#ifndef ALVIDAA_NATIVE_PRESENTATION_HPP
#define ALVIDAA_NATIVE_PRESENTATION_HPP
#include "shell.hpp"
extern "C" {
#include "../launcher.h"
}
namespace alvidaa {
class Presentation {
public:
    Presentation(int assets,int state,Hooks hooks=Hooks());
    Shell shell;
    launcher_presentation interface;
    void resume();
    // False means the caller must retain graphics, context and this object.
    bool suspend();
    static uint64_t monotonicMs();
    static int64_t wallMs();
private:
    static int poll(void *);
    static int prepareRelease(void *,int forced);
    static DFBResult draw(IDirectFBSurface *,int,int,void *);
};
}
#endif
