/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "model.h"
int launcher_key(struct launcher_model *m, enum launcher_key key, int down)
{
    if (!m || key < 0 || key >= LAUNCH_KEY_COUNT) return 0;
    unsigned bit = 1u << key;
    if (!down) { m->held &= ~bit; return 0; }
    if (m->held & bit) return 0;
    m->held |= bit;
    unsigned old = m->selected;
    switch (key) {
    case LAUNCH_UP: if (m->selected >= 3) m->selected -= 3; break;
    case LAUNCH_DOWN: if (m->selected < 3) m->selected += 3; break;
    case LAUNCH_LEFT: if (m->selected % 3) --m->selected; break;
    case LAUNCH_RIGHT: if (m->selected % 3 < 2) ++m->selected; break;
    case LAUNCH_SELECT:
        if (m->selected == 5) m->exiting = 1;
        else m->notice = 1; /* Honest prototype: no launch implementation yet. */
        return 1;
    case LAUNCH_HOME: case LAUNCH_BACK: m->exiting = 1; return 1;
    default: return 0;
    }
    if (old != m->selected) { m->notice = 0; return 1; }
    return 0;
}
void launcher_unfocus(struct launcher_model *m) { if (m) m->held = 0; }
