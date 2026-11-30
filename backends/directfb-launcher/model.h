/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ALVIDAA_LAUNCHER_MODEL_H
#define ALVIDAA_LAUNCHER_MODEL_H
enum launcher_key {
    LAUNCH_UP, LAUNCH_DOWN, LAUNCH_LEFT, LAUNCH_RIGHT, LAUNCH_SELECT, LAUNCH_BACK, LAUNCH_HOME,
    LAUNCH_KEY_COUNT, /* Legacy model remains seven-key; native UI consumes digits. */
    LAUNCH_DIGIT0=LAUNCH_KEY_COUNT, LAUNCH_DIGIT1, LAUNCH_DIGIT2, LAUNCH_DIGIT3,
    LAUNCH_DIGIT4, LAUNCH_DIGIT5, LAUNCH_DIGIT6, LAUNCH_DIGIT7, LAUNCH_DIGIT8, LAUNCH_DIGIT9
};
struct launcher_model { unsigned selected, held; int notice, exiting; };
/* Repeat suppression is window-local; focus loss clears the held-key set. */
int launcher_key(struct launcher_model *, enum launcher_key, int down);
void launcher_unfocus(struct launcher_model *);
#endif
