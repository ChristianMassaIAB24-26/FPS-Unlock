// Sustituye lo que la prueba necesita controlar: reloj, titulo y GX2.
// Se incluye justo antes de src/main.cpp.
#pragma once
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <stdint.h>

inline uint64_t gTitleId;
inline OSTime gNow = 1;          // reloj de la prueba
inline uint32_t gInterval = 1;   // intervalo que "tiene" GX2
inline int gSwaps;
inline int gSleeps;              // esperas del tope de 60

inline OSTime test_time() {
    return gNow;
}
inline void test_sleep(OSTime ticks) {
    gSleeps++;
    gNow += ticks;
}
inline uint32_t test_GetSwapInterval() {
    return gInterval;
}
inline void test_SetSwapInterval(uint32_t interval) {
    gInterval = interval;
}
inline void test_SwapScanBuffers() {
    gSwaps++;
}

#define OSGetTitleID() gTitleId
#define OSGetSystemTime test_time
#define OSSleepTicks test_sleep
#define GX2GetSwapInterval test_GetSwapInterval
#define GX2SetSwapInterval test_SetSwapInterval
#define GX2SwapScanBuffers test_SwapScanBuffers
