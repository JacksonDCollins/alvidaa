// SPDX-License-Identifier: MIT
// Host-only fake DSO control surface, not part of the vendor ABI.
#pragma once
extern "C" {
int fake_creates();
int fake_destroys();
int fake_connections();
int fake_invocations();
int fake_overlaps();
int fake_disconnects();
void fake_fail_connect(int ordinal,int mode);
void fake_emit(int observer,int kind);
void fake_read_event(int kind);
void fake_block_invoke();
void fake_wait_invoke();
void fake_release_invoke();
void fake_late_callbacks();
void fake_last_getter_hook(void (*)());
void fake_invoke_hook(void (*)());
void fake_block_getter();
void fake_wait_getter();
void fake_release_getter();
void fake_forbid_reads(bool);
int fake_reads();
void fake_invoke_mode(int);
void fake_hdr_policy(bool present,int value);
}
