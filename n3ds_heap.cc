/*
 *  n3ds_heap.cc - Memory set-up for the Nintendo 3DS port.
 *
 *  Copyright (C) 2026  The Exult Team
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */

#ifdef __3DS__

#	include "n3ds_gpu.h"

#	include <3ds.h>

#	include <cstdio>

extern "C" {

extern char* fake_heap_start;
extern char* fake_heap_end;
extern u32   __ctru_heap;
extern u32   __ctru_linear_heap;
extern u32   __ctru_heap_size;
extern u32   __ctru_linear_heap_size;
extern void (*__system_retAddr)(void);

// Exult needs far more stack than the 3DS default (usecode interpreter,
// pathfinding, deep C++ call chains). The stack is carved out of the heap.
unsigned int __stacksize__ = 4 * 1024 * 1024;

// libctru reserves 32 MB of "linear" memory for GPU-side buffers by default.
// Exult only needs the framebuffers and audio buffers there, so keep most of
// the RAM for the game itself.
u32 __ctru_linear_heap_size = 8 * 1024 * 1024;

/*
 *  Replaces libctru's weak __system_allocateHeaps(). The stock version asks
 *  the kernel for every last byte the commit limit allows and panics
 *  (svcBreak) if the kernel says no - which it does on real hardware when
 *  the request fills the whole application memory region. Here we ask for a
 *  little less and, if that still fails, back off in 4 MB steps.
 */
void __system_allocateHeaps(void) {
	Handle reslimit = 0;
	if (R_FAILED(svcGetResourceLimit(&reslimit, CUR_PROCESS_HANDLE))) {
		svcBreak(USERBREAK_PANIC);
	}
	s64               maxCommit = 0;
	s64               curCommit = 0;
	ResourceLimitType type      = RESLIMIT_COMMIT;
	svcGetResourceLimitLimitValues(&maxCommit, reslimit, &type, 1);
	svcGetResourceLimitCurrentValues(&curCommit, reslimit, &type, 1);
	svcCloseHandle(reslimit);
	const u32 remaining = static_cast<u32>(maxCommit - curCommit) & ~0xFFFu;

	// Linear (physically contiguous) memory first: screens and sound.
	if (__ctru_linear_heap_size == 0 || __ctru_linear_heap_size > remaining / 4) {
		__ctru_linear_heap_size = (remaining / 4) & ~0xFFFu;
	}
	Result rc = svcControlMemory(
			&__ctru_linear_heap, 0, 0, __ctru_linear_heap_size, MEMOP_ALLOC_LINEAR,
			MEMPERM_READWRITE);
	if (R_FAILED(rc)) {
		svcBreak(USERBREAK_PANIC);
	}

	// Application heap: as much as the kernel will actually give us.
	u32 want = remaining - __ctru_linear_heap_size;
	if (want > 4u * 1024 * 1024) {
		want -= 4u * 1024 * 1024;    // headroom for kernel objects / threads
	}
	want &= ~0xFFFu;
	for (;;) {
		__ctru_heap = OS_HEAP_AREA_BEGIN;
		rc          = svcControlMemory(
                &__ctru_heap, OS_HEAP_AREA_BEGIN, 0, want, MEMOP_ALLOC, MEMPERM_READWRITE);
		if (R_SUCCEEDED(rc)) {
			break;
		}
		if (want <= 16u * 1024 * 1024) {
			svcBreak(USERBREAK_PANIC);
		}
		want -= 4u * 1024 * 1024;
	}
	__ctru_heap_size = want;

	mappableInit(OS_MAP_AREA_BEGIN, OS_MAP_AREA_END);

	fake_heap_start = reinterpret_cast<char*>(__ctru_heap);
	fake_heap_end   = fake_heap_start + __ctru_heap_size;
}

// True on a New 3DS / New 2DS (the extra CPU speed and the 124 MB of
// application memory are what this port needs).
bool n3ds_is_new_3ds(void) {
	// SDL turns the fast clock on; a 64 MB package is the "Old 3DS" test build.
	if (__ctru_heap_size + __ctru_linear_heap_size <= 64u * 1024 * 1024) {
		osSetSpeedupEnable(false);
	}
	bool is_new = false;
	if (R_FAILED(APT_CheckNew3DS(&is_new))) {
		return false;
	}
	return is_new;
}

/*
 *  The sound is mixed on the processor core of the system, of which SDL asks
 *  for 30%. At 268 MHz many sounds at once can need more than that.
 */
void n3ds_more_sound_time(void) {
	for (const u32 percent : {70u, 50u}) {
		if (R_SUCCEEDED(APT_SetAppCpuTimeLimit(percent))) {
			break;
		}
	}
	u32 now = 0;
	APT_GetAppCpuTimeLimit(&now);
	std::printf("Exult 3DS: %lu%% of the system core for the sound\n", static_cast<unsigned long>(now));
}

// The original 3DS, or a New 3DS running the 64 MB test build.
bool n3ds_is_slow(void) {
	static const bool slow = [] {
		bool is_new = false;
		return __ctru_heap_size + __ctru_linear_heap_size <= 64u * 1024 * 1024 || R_FAILED(APT_CheckNew3DS(&is_new)) || !is_new;
	}();
	return slow;
}

// Milliseconds x 10 for a fixed calculation: some 112 at 804 MHz, 337 at 268.
unsigned n3ds_clock_test(void) {
	volatile u32 x     = 1;
	const u64    start = svcGetSystemTick();
	for (int i = 0; i < 1000000; i++) {
		x = x * 1664525u + 1013904223u;
	}
	return static_cast<unsigned>((svcGetSystemTick() - start) * 10 / 268112);
}

static void force_close(void* arg) {
	(void)arg;
	svcSleepThread(6000000000LL);
	APT_PrepareToCloseApplication(true);
	APT_CloseApplication(nullptr, 0, 0);
}

static void force_exit(void* arg) {
	(void)arg;
	svcSleepThread(9000000000LL);
	svcExitProcess();
}

// The HOME menu shows "Closing software" until the program is really gone, so
// make sure it goes even if something gets stuck on the way out.
void n3ds_start_exit_timer(void) {
	if (!envIsHomebrew()) {
		threadCreate(force_close, nullptr, 0x1000, 0x18, -2, true);
	}
	threadCreate(force_exit, nullptr, 0x1000, 0x18, -2, true);
}

void __appExit(void);

// End the whole process at once. The usual way out (__libctru_exit) gives the
// heap back first, and threads that still run (SDL's timers) then crash.
[[noreturn]] void n3ds_end_process(void) {
	const bool installed = !envIsHomebrew();
	n3ds_gpu_exit();
	gfxExit();
	__appExit();    // Closes the SD card and services.
	// aptExit() only gets the closing ready and leaves the last step here.
	// Without it the HOME menu takes the exit for a crash and restarts the
	// console.
	if (installed && __system_retAddr != nullptr) {
		__system_retAddr();
	}
	svcExitProcess();
}

}    // extern "C"

#endif    // __3DS__
