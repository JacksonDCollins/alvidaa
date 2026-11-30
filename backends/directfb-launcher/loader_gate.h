/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ALVIDAA_LOADER_GATE_H
#define ALVIDAA_LOADER_GATE_H
#ifdef __cplusplus
extern "C" {
#endif
/* Link loader_gate.c into the executable, not a DSO. Call at the beginning of
 * main and return normally on failure so completed DSO initializers get fini. */
int alvidaa_loader_enter_main(void);
int alvidaa_loader_cancelled(void);
#ifdef __cplusplus
}
#endif
#endif
