// Sustituye lo que la prueba necesita controlar: reloj, titulo, memoria y GX2.
// Se incluye justo antes de src/main.cpp.
#pragma once
#include <coreinit/memory.h>
#include <coreinit/memorymap.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <gx2/event.h>
#include <gx2/swap.h>
#include <stdint.h>

inline uint64_t gTitleId;
inline OSTime gNow = 1;          // reloj de la prueba
inline uint32_t gInterval = 1;   // intervalo que "tiene" GX2
inline int gSleeps;              // esperas del tope de 60

// La tele a 60 Hz. Cada imagen entregada se muestra en un refresco posterior, separada de la
// anterior por el intervalo.
inline OSTime Refresh() {
    return OSTimerClockSpeed / 60;
}
inline uint32_t gSwapCount;
inline OSTime gLastFlip; // en refrescos
inline int gRealWaits;
inline void test_WaitForVsync() {
    gNow += Refresh() - gNow % Refresh();
    gRealWaits++;
}
inline void test_GetSwapStatus(uint32_t *swaps, uint32_t *flips, OSTime *, OSTime *) {
    *swaps = gSwapCount;
    *flips = gNow / Refresh() >= gLastFlip ? gSwapCount : gSwapCount - 1;
}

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
    gSwapCount++;
    OSTime next = gNow / Refresh() + 1;
    gLastFlip   = gLastFlip + gInterval > next ? gLastFlip + gInterval : next;
}

// Memoria del juego que recorre el plugin.
alignas(0x1000) inline uint32_t gArena[0x40000]; // 1 MB
inline int test_GetMemBound(OSMemoryType, uint32_t *addr, uint32_t *size) {
    *addr = (uint32_t) gArena;
    *size = sizeof(gArena);
    return 0;
}

// Cemu 2.6 responde 0 para cualquier direccion. Aqui solo vale la memoria de la prueba.
inline BOOL test_IsAddressValid(uint32_t addr) {
    return addr >= (uint32_t) gArena && addr < (uint32_t) gArena + sizeof(gArena);
}

#define OSIsAddressValid test_IsAddressValid
#define OSGetMemBound test_GetMemBound
#define GX2WaitForVsync test_WaitForVsync
#define GX2GetSwapStatus test_GetSwapStatus
#define OSGetTitleID() gTitleId
#define OSGetSystemTime test_time
#define OSSleepTicks test_sleep
#define GX2GetSwapInterval test_GetSwapInterval
#define GX2SetSwapInterval test_SetSwapInterval
#define GX2SwapScanBuffers test_SwapScanBuffers
