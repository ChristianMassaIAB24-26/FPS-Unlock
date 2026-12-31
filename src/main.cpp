// FPS Unlock: cambia el limite de fps de los juegos de Wii U desde el menu de plugins,
// y muestra los fps reales. En Breath of the Wild ajusta ademas el reloj del juego (ver vfr.h).
#include <coreinit/memory.h>
#include <coreinit/memorymap.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <coreinit/title.h>
#include <gx2/event.h>
#include <gx2/swap.h>
#include <notifications/notifications.h>
#include <wups.h>
#include <wups/config/WUPSConfigItemBoolean.h>
#include <wups/config/WUPSConfigItemMultipleValues.h>
#include <wups/config/WUPSConfigItemStub.h>
#include <wups/config_api.h>

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <vector>

#include "frametime.h"
#include "vfr.h"

WUPS_PLUGIN_NAME("FPS Unlock");
WUPS_PLUGIN_DESCRIPTION("Cambia el limite de fps de los juegos y muestra los fps");
WUPS_PLUGIN_VERSION("0.5");
WUPS_PLUGIN_AUTHOR("ChristianMassaIAB24-26");
WUPS_PLUGIN_LICENSE("GPL-3.0-or-later");

WUPS_USE_WUT_DEVOPTAB();
WUPS_USE_STORAGE("fpsunlock");

namespace {

// tests/cemu sustituye esta ruta para probar el plugin sin consola.
#ifndef FPS_LOG_PATH
#define FPS_LOG_PATH "fs:/vol/external01/wiiu/fpsunlock.log"
#endif

constexpr const char *LOG_PATH = FPS_LOG_PATH;

// Fotogramas en modo Original al volver del menu HOME (ver OnFrame).
constexpr uint32_t RECOVER_FRAMES = 60;

// BotW: fotogramas (unos 5 minutos a 30 fps) para dar por buena la sesion. Una salida normal
// tambien la da por buena; un cuelgue, no, y el siguiente arranque empieza en Original.
constexpr uint32_t GUARD_FRAMES = 9000;

// BotW: memoria revisada por fotograma, vueltas completas y descanso entre ellas al buscar el reloj.
constexpr uint32_t SCAN_PAGE          = 0x1000;
constexpr uint32_t SCAN_PAGES         = 1024;
constexpr uint32_t SCAN_PASSES        = 10;
constexpr uint32_t SCAN_PAUSE_FRAMES  = 300;

// BotW: esperas de vsync que se saltan como mucho en un fotograma. Si el juego pide mas, se
// espera de verdad, para no dejar un bucle girando sin fin.
constexpr uint32_t MAX_SKIPPED_WAITS = 4;

enum Mode : int32_t {
    MODE_ORIGINAL = 0,
    MODE_60       = 1,
    MODE_UNCAPPED = 2,
    MODE_30       = 3,
    MODE_60_VSYNC = 4, // los nuevos, al final: el numero se guarda en los ajustes
    MODE_COUNT
};
constexpr const char *MODE_NAMES[MODE_COUNT] = {"original", "tope 60", "sin limite", "30 reales", "60 con vsync"};

// Ajustes
int32_t sMode  = MODE_ORIGINAL; // se guarda por juego
bool sShowFps  = true;

// Estado del juego en curso
bool sActive;
bool sIsBotw;
uint64_t sTitleId;
char sModeKey[32];

bool sForced;
bool sGameIntervalKnown;
uint32_t sGameInterval;
uint32_t sIntervalBeforeForce;

FpsStats sStats[MODE_COUNT]; // una por modo
OSTime sLastFrame;
OSTime sNextFrame;   // con tope: cuando puede salir el siguiente fotograma
uint32_t sRecover;   // fotogramas que quedan de la vuelta del menu HOME
OSTime sWindowStart;
uint32_t sWindowFrames;
bool sStatsWritten;

// Breath of the Wild
VfrClock sClock;
bool sPartialLogged;
uint32_t sScanAddr;
uint32_t sScanEnd;
uint32_t sScanPasses;
uint32_t sScanPause;
uint32_t sScanReadable; // paginas leidas en esta vuelta, para el registro
bool sGuardPending;
uint32_t sGuardFrames;
volatile uint32_t sSkippedWaits; // en este fotograma
volatile uint32_t sWaitCalls;    // para el registro
volatile uint32_t sSwapStatusCalls;
uint32_t sReportFrames;
uint32_t sReports;

NotificationModuleHandle sNotification;
bool sNotificationReady;

void Log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void Log(const char *fmt, ...) {
    FILE *f = fopen(LOG_PATH, "a");
    if (!f) return;
    va_list args;
    va_start(args, fmt);
    vfprintf(f, fmt, args);
    va_end(args);
    fputc('\n', f);
    fclose(f);
}

// --- logica ---

bool IsGameTitle(uint64_t titleId) {
    uint32_t high = (uint32_t) (titleId >> 32);
    return high == 0x00050000 || high == 0x00050002;
}

bool IsBotwTitle(uint64_t titleId) {
    return titleId == 0x00050000101C9300ULL || // JPN
           titleId == 0x00050000101C9400ULL || // USA
           titleId == 0x00050000101C9500ULL;   // EUR
}

// En BotW no se fuerza nada hasta encontrar su reloj: sin ajustarlo, el juego iria acelerado.
int32_t EffectiveMode() {
    if (!sActive || sRecover) return MODE_ORIGINAL;
    if (sIsBotw && !sClock.attached()) return MODE_ORIGINAL;
    return sMode;
}

// Refrescos de la tele que dura cada imagen: 1 es sincronizar a 60, 0 es no sincronizar.
uint32_t ForcedInterval(int32_t mode) {
    return mode == MODE_60_VSYNC ? 1 : 0;
}

// El juego fija su intervalo. ApplyInterval llama a la funcion real y no pasa por aqui.
DECL_FUNCTION(void, GX2SetSwapInterval, uint32_t interval) {
    sGameInterval      = interval;
    sGameIntervalKnown = true;
    int32_t mode       = EffectiveMode();
    if (mode != MODE_ORIGINAL) {
        interval = ForcedInterval(mode);
        sForced  = true;
    }
    real_GX2SetSwapInterval(interval);
}

void ApplyInterval() {
    int32_t mode     = EffectiveMode();
    uint32_t current = GX2GetSwapInterval();
    uint32_t wanted;
    if (mode == MODE_ORIGINAL) {
        if (!sForced) return; // nunca se ha tocado: no hacer nada
        wanted  = sGameIntervalKnown ? sGameInterval : sIntervalBeforeForce;
        sForced = false;
    } else {
        if (!sForced) sIntervalBeforeForce = current;
        wanted  = ForcedInterval(mode);
        sForced = true;
    }
    if (wanted != current) real_GX2SetSwapInterval(wanted);
}

void ShowNotification(float fps) {
    if (!sNotificationReady) return;
    if (!sShowFps) {
        if (sNotification) {
            NotificationModule_FinishDynamicNotification(sNotification, 0.0f);
            sNotification = 0;
        }
        return;
    }
    char text[96];
    snprintf(text, sizeof(text), "%.1f fps | %s", (double) fps, MODE_NAMES[EffectiveMode()]);
    if (!sNotification) {
        NotificationModuleHandle handle = 0;
        if (NotificationModule_AddDynamicNotification(text, &handle) == NOTIFICATION_MODULE_RESULT_SUCCESS) {
            sNotification = handle;
        }
    } else {
        NotificationModule_UpdateDynamicNotificationText(sNotification, text);
    }
}

// Tope sin sincronizacion vertical. Con ella (intervalo 1) un fotograma que tarda algo
// mas de 33 ms se retiene hasta los 50 ms y el juego cae a 20 fps.
void LimitTo(OSTime frameTicks) {
    OSTime now = OSGetSystemTime();
    if (sNextFrame > now) {
        OSSleepTicks(sNextFrame - now);
        now = sNextFrame;
    }
    sNextFrame = now + frameTicks;
}

// --- Breath of the Wild ---

void SetGuard(bool pending) {
    if (sGuardPending == pending) return;
    sGuardPending = pending;
    sGuardFrames  = 0;
    WUPSStorageAPI::Store("botwPending", pending);
    WUPSStorageAPI::SaveStorage();
}

void LogClockMemory(const volatile uint32_t *table) {
    for (int i = -16; i < 64; i += 8) {
        Log("  %+04d: %08X %08X %08X %08X %08X %08X %08X %08X", i, (unsigned) table[i], (unsigned) table[i + 1],
            (unsigned) table[i + 2], (unsigned) table[i + 3], (unsigned) table[i + 4], (unsigned) table[i + 5],
            (unsigned) table[i + 6], (unsigned) table[i + 7]);
    }
}

// Revisa un trozo de la memoria del juego en cada fotograma hasta encontrar el reloj.
void ScanForClock() {
    if (sScanPasses >= SCAN_PASSES) return;
    if (sScanPause) {
        sScanPause--;
        return;
    }
    if (sScanAddr == 0) {
        uint32_t start = 0, size = 0;
        if (OSGetMemBound(OS_MEM2, &start, &size) != 0 || size < 2 * SCAN_PAGE) {
            sScanPasses = SCAN_PASSES;
            Log("BotW: no se puede consultar la memoria del juego");
            return;
        }
        sScanAddr     = (start + SCAN_PAGE - 1) & ~(SCAN_PAGE - 1);
        sScanEnd      = (start + size) & ~(SCAN_PAGE - 1);
        sScanReadable = 0;
    }

    OSTime limit = OSGetSystemTime() + (OSTime) OSTimerClockSpeed / 500; // 2 ms
    for (uint32_t pages = 0; pages < SCAN_PAGES && sScanAddr < sScanEnd; pages++, sScanAddr += SCAN_PAGE) {
        if (OSGetSystemTime() > limit) return;
        if (!OSIsAddressValid(sScanAddr)) continue;
        sScanReadable++;
        for (uint32_t addr = sScanAddr; addr < sScanAddr + SCAN_PAGE; addr += 4) {
            volatile uint32_t *word = (volatile uint32_t *) addr;
            if (!VfrMayStartAt(*word, addr)) continue;
            if (!OSIsAddressValid(addr - 0x40) || !OSIsAddressValid(addr + 0x100)) continue;
            VfrMatch match = VfrCheck(word, addr);
            if (match == VfrMatch::Full) {
                sClock.attach(word, addr);
                Log("BotW: reloj encontrado en %08X, diseno %u fps", (unsigned) addr, (unsigned) sClock.designFps());
                return;
            }
            if (match == VfrMatch::Partial && !sPartialLogged) {
                sPartialLogged = true;
                Log("BotW: reloj con una forma distinta de la esperada en %08X, no se toca", (unsigned) addr);
                LogClockMemory(word);
            }
        }
    }
    if (sScanAddr >= sScanEnd) {
        sScanAddr  = 0;
        sScanPause = SCAN_PAUSE_FRAMES;
        if (++sScanPasses == SCAN_PASSES) {
            Log("BotW: no se encuentra el reloj del juego; se queda en Original (%u paginas leidas hasta %08X)",
                (unsigned) sScanReadable, (unsigned) sScanEnd);
        }
    }
}

void ResetCounters() {
    sReportFrames    = 0;
    sWaitCalls       = 0;
    sSwapStatusCalls = 0;
}

// Tres lineas de registro, una cada 600 fotogramas, para saber como espera el juego al vsync.
void ReportBotw() {
    if (sReports >= 3 || ++sReportFrames < 600) return;
    Log("BotW: en %u fotogramas, esperas de vsync %u, consultas de estado %u; proporcion %.3f, intervalo %u",
        (unsigned) sReportFrames, (unsigned) sWaitCalls, (unsigned) sSwapStatusCalls, (double) sClock.ratio(), (unsigned) sClock.interval());
    sReports++;
    ResetCounters();
}

void BotwFrame(int32_t mode, float frameSeconds) {
    sSkippedWaits = 0;
    if (sMode != MODE_ORIGINAL && !sClock.attached()) ScanForClock();
    if (mode == MODE_ORIGINAL) {
        sClock.release();
        return;
    }
    if (!sClock.drive(frameSeconds)) {
        Log("BotW: el reloj del juego ya no es valido; se busca otra vez");
        sScanAddr = sScanPasses = sScanPause = 0;
        return;
    }
    if (!sGuardFrames) SetGuard(true);
    if (sGuardPending && ++sGuardFrames >= GUARD_FRAMES) {
        SetGuard(false);
        sGuardFrames = 1; // no volver a pedirlo en esta sesion
    }
    ReportBotw();
}

const char *BotwStatusText() {
    if (sClock.attached()) return "BotW (experimental): reloj encontrado, 60 fps como mucho";
    if (sMode == MODE_ORIGINAL) return "BotW (experimental): elige un modo";
    if (sScanPasses >= SCAN_PASSES) return "BotW: reloj no encontrado, no se toca";
    return "BotW (experimental): buscando el reloj del juego";
}

// true si esta espera se puede saltar.
bool SkipWait() {
    if (!sClock.driving() || sSkippedWaits >= MAX_SKIPPED_WAITS) return false;
    sSkippedWaits = sSkippedWaits + 1;
    return true;
}

void OnFrame() {
    if (!sActive) return;

    // Al volver del menu HOME sin sincronizacion, la imagen a veces no se refresca. Se arregla
    // pasando un momento por Original, como hacerlo a mano en el menu. El aviso de Aroma es
    // ON_ACQUIRED_FOREGROUND; un paron de mas de un segundo cuenta igual, por si no llega.
    if (sLastFrame != 0 && OSGetSystemTime() - sLastFrame > (OSTime) OSTimerClockSpeed) sRecover = RECOVER_FRAMES;

    int32_t mode = EffectiveMode();
    ApplyInterval();
    // La tele va a 59,94 Hz.
    if (mode == MODE_30) LimitTo((OSTime) OSTimerClockSpeed * 1001 / 30000);
    else if (mode == MODE_60 || (mode == MODE_UNCAPPED && sIsBotw)) LimitTo((OSTime) OSTimerClockSpeed * 1001 / 60000);

    OSTime now = OSGetSystemTime();
    if (sLastFrame == 0) {
        sLastFrame   = now;
        sWindowStart = now;
        return;
    }
    float frameSeconds = (float) (now - sLastFrame) / (float) OSTimerClockSpeed;
    sLastFrame         = now;
    if (sIsBotw) BotwFrame(mode, frameSeconds);

    if (sRecover) { // no cuenta para el contador ni para el resumen
        sRecover--;
        sWindowStart  = now;
        sWindowFrames = 0;
        return;
    }

    sWindowFrames++;
    float windowSeconds = (float) (now - sWindowStart) / (float) OSTimerClockSpeed;
    if (windowSeconds >= 1.0f) {
        // Las ventanas largas son pausas o cargas: no cuentan.
        if (windowSeconds < 3.0f) sStats[mode].addWindow(sWindowFrames, windowSeconds);
        ShowNotification((float) sWindowFrames / windowSeconds);
        sWindowStart  = now;
        sWindowFrames = 0;
    }
}

void WriteStats() {
    if (!sActive || sStatsWritten) return;
    sStatsWritten                 = true;
    for (int i = 0; i < MODE_COUNT; i++) {
        const FpsStats &s = sStats[i];
        if (s.seconds <= 0.0f) continue;
        Log("resumen [%s]: %.0f s, media %.1f fps, minimo %.1f, maximo %.1f", MODE_NAMES[i], (double) s.seconds,
            (double) (s.frames / s.seconds), (double) s.minWindow, (double) s.maxWindow);
    }
}

// --- menu de configuracion ---

void ModeChanged(ConfigItemMultipleValues *, uint32_t value) {
    sMode = (int32_t) value;
    if (sActive) WUPSStorageAPI::Store(sModeKey, sMode);
    sScanPasses = 0; // elegir modo otra vez repite la busqueda
}

void BoolChanged(ConfigItemBoolean *item, bool value) {
    if (strcmp(item->identifier, "showFps") == 0) {
        sShowFps = value;
        WUPSStorageAPI::Store("showFps", value);
    }
}

WUPSConfigAPICallbackStatus MenuOpened(WUPSConfigCategoryHandle rootHandle) {
    WUPSConfigCategory root = WUPSConfigCategory(rootHandle);
    try {
        if (!sActive) {
            root.add(WUPSConfigItemStub::Create("Abre este menu dentro de un juego"));
            return WUPSCONFIG_API_CALLBACK_RESULT_SUCCESS;
        }
        std::vector<WUPSConfigItemMultipleValues::ValuePair> modes = {
                {MODE_ORIGINAL, "Original (no tocar)"},
                {MODE_30, "30 fps reales (sin caer a 20)"},
                {MODE_60, "Tope de 60 fps (sin vsync)"},
                {MODE_UNCAPPED, "Sin limite"},
        };
        // En BotW no: con vsync volveria a caer a 30 y a 20, y su bucle de espera no esta probado asi.
        if (!sIsBotw) modes.insert(modes.begin() + 2, {MODE_60_VSYNC, "60 fps con vsync (sin cortes)"});
        root.add(WUPSConfigItemMultipleValues::CreateFromValue("mode", "Fps de este juego", (int32_t) MODE_ORIGINAL,
                                                               sMode, modes, ModeChanged));
        if (sIsBotw) root.add(WUPSConfigItemStub::Create(BotwStatusText()));
        root.add(WUPSConfigItemBoolean::Create("showFps", "Mostrar fps", true, sShowFps, BoolChanged));
    } catch (std::exception &e) {
        return WUPSCONFIG_API_CALLBACK_RESULT_ERROR;
    }
    return WUPSCONFIG_API_CALLBACK_RESULT_SUCCESS;
}

void MenuClosed() {
    WUPSStorageAPI::SaveStorage();
}

} // namespace

// --- funciones del juego interceptadas ---

DECL_FUNCTION(void, GX2SwapScanBuffers) {
    OnFrame();
    real_GX2SwapScanBuffers();
}

// Al empezar cada fotograma, BotW repite "esperar al vsync, consultar el estado" hasta que se han
// mostrado todas las imagenes entregadas. Con su reloj en marcha, se salta la espera y se le dice
// que ya no queda ninguna pendiente.
DECL_FUNCTION(void, GX2WaitForVsync) {
    sWaitCalls = sWaitCalls + 1;
    if (!SkipWait()) real_GX2WaitForVsync();
}

DECL_FUNCTION(void, GX2GetSwapStatus, uint32_t *swapCount, uint32_t *flipCount, OSTime *lastFlip, OSTime *lastVsync) {
    sSwapStatusCalls = sSwapStatusCalls + 1;
    real_GX2GetSwapStatus(swapCount, flipCount, lastFlip, lastVsync);
    if (sClock.driving() && sSkippedWaits && swapCount && flipCount) *flipCount = *swapCount;
}

WUPS_MUST_REPLACE_FOR_PROCESS(GX2SetSwapInterval, WUPS_LOADER_LIBRARY_GX2, GX2SetSwapInterval,
                              WUPS_FP_TARGET_PROCESS_GAME);
WUPS_MUST_REPLACE_FOR_PROCESS(GX2SwapScanBuffers, WUPS_LOADER_LIBRARY_GX2, GX2SwapScanBuffers,
                              WUPS_FP_TARGET_PROCESS_GAME);
WUPS_MUST_REPLACE_FOR_PROCESS(GX2WaitForVsync, WUPS_LOADER_LIBRARY_GX2, GX2WaitForVsync, WUPS_FP_TARGET_PROCESS_GAME);
WUPS_MUST_REPLACE_FOR_PROCESS(GX2GetSwapStatus, WUPS_LOADER_LIBRARY_GX2, GX2GetSwapStatus, WUPS_FP_TARGET_PROCESS_GAME);

// --- ciclo de vida ---

INITIALIZE_PLUGIN() {
    WUPSConfigAPIOptionsV1 options = {.name = "FPS Unlock"};
    WUPSConfigAPI_Init(options, MenuOpened, MenuClosed);
}

ON_APPLICATION_START() {
    sTitleId = OSGetTitleID();
    sActive  = IsGameTitle(sTitleId);
    sIsBotw  = IsBotwTitle(sTitleId);

    sForced            = false;
    sGameIntervalKnown = false;
    sLastFrame         = 0;
    sNextFrame         = 0;
    sRecover           = 0;
    sWindowFrames      = 0;
    sStatsWritten      = false;
    sNotification      = 0;
    sClock             = VfrClock();
    sPartialLogged     = false;
    sScanAddr = sScanEnd = sScanPasses = sScanPause = sScanReadable = 0;
    sGuardPending      = false;
    sGuardFrames       = 0;
    sSkippedWaits      = 0;
    sReports           = 0;
    ResetCounters();
    for (FpsStats &s : sStats) s.reset();

    if (!sActive) return;

    snprintf(sModeKey, sizeof(sModeKey), "mode_%016llX", (unsigned long long) sTitleId);
    sMode = MODE_ORIGINAL;
    WUPSStorageAPI::GetOrStoreDefault(sModeKey, sMode, (int32_t) MODE_ORIGINAL);
    if (sMode < MODE_ORIGINAL || sMode >= MODE_COUNT || (sIsBotw && sMode == MODE_60_VSYNC)) sMode = MODE_ORIGINAL;
    WUPSStorageAPI::GetOrStoreDefault("showFps", sShowFps, true);
    bool pending = false;
    if (sIsBotw) WUPSStorageAPI::GetOrStoreDefault("botwPending", pending, false);
    if (pending) { // la sesion anterior no duro lo suficiente ni salio con normalidad
        sMode = MODE_ORIGINAL;
        WUPSStorageAPI::Store(sModeKey, sMode);
        WUPSStorageAPI::Store("botwPending", false);
        Log("BotW: la sesion anterior no termino bien; modo devuelto a Original");
    }
    WUPSStorageAPI::SaveStorage();

    sNotificationReady = NotificationModule_InitLibrary() == NOTIFICATION_MODULE_RESULT_SUCCESS;

    Log("--- titulo %016llX, modo %d", (unsigned long long) sTitleId, (int) sMode);
}

ON_ACQUIRED_FOREGROUND() {
    sRecover = RECOVER_FRAMES;
}

ON_APPLICATION_REQUESTS_EXIT() {
    WriteStats();
    SetGuard(false);
    if (sNotification) {
        NotificationModule_FinishDynamicNotification(sNotification, 0.0f);
        sNotification = 0;
    }
}

ON_APPLICATION_ENDS() {
    WriteStats();
    sClock.detach();
    if (sNotificationReady) {
        NotificationModule_DeInitLibrary();
        sNotificationReady = false;
    }
    sActive = false;
}
