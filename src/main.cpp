// FPS Unlock: cambia el limite de fps de los juegos de Wii U desde el menu de plugins,
// y muestra los fps reales.
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <coreinit/title.h>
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

#include "frametime.h"

WUPS_PLUGIN_NAME("FPS Unlock");
WUPS_PLUGIN_DESCRIPTION("Cambia el limite de fps de los juegos y muestra los fps");
WUPS_PLUGIN_VERSION("0.3");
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

enum Mode : int32_t {
    MODE_ORIGINAL = 0,
    MODE_60       = 1,
    MODE_UNCAPPED = 2,
};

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

FpsStats sStats[3]; // una por modo
OSTime sLastFrame;
OSTime sNextFrame;   // tope de 60: cuando puede salir el siguiente fotograma
uint32_t sRecover;   // fotogramas que quedan de la vuelta del menu HOME
OSTime sWindowStart;
uint32_t sWindowFrames;
bool sStatsWritten;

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

// BotW no se toca: su logica va a 30 fps y, sin corregirla, el juego iria acelerado.
int32_t EffectiveMode() {
    if (!sActive || sIsBotw || sRecover) return MODE_ORIGINAL;
    return sMode;
}

// El juego fija su intervalo. ApplyInterval llama a la funcion real y no pasa por aqui.
DECL_FUNCTION(void, GX2SetSwapInterval, uint32_t interval) {
    sGameInterval      = interval;
    sGameIntervalKnown = true;
    int32_t mode       = EffectiveMode();
    if (mode != MODE_ORIGINAL) {
        interval = 0;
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
        wanted  = 0;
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
    static const char *const kLabel[] = {"original", "tope 60", "sin limite"};
    snprintf(text, sizeof(text), "%.1f fps | %s", (double) fps, kLabel[EffectiveMode()]);
    if (!sNotification) {
        NotificationModuleHandle handle = 0;
        if (NotificationModule_AddDynamicNotification(text, &handle) == NOTIFICATION_MODULE_RESULT_SUCCESS) {
            sNotification = handle;
        }
    } else {
        NotificationModule_UpdateDynamicNotificationText(sNotification, text);
    }
}

// Tope de 60 sin sincronizacion vertical. Con ella (intervalo 1) un fotograma que tarda algo
// mas de 33 ms se retiene hasta los 50 ms y el juego cae a 20 fps.
void LimitTo60() {
    OSTime now = OSGetSystemTime();
    if (sNextFrame > now) {
        OSSleepTicks(sNextFrame - now);
        now = sNextFrame;
    }
    sNextFrame = now + (OSTime) OSTimerClockSpeed * 1001 / 60000; // 59,94 Hz, como la tele
}

void OnFrame() {
    if (!sActive) return;

    // Al volver del menu HOME sin sincronizacion, la imagen a veces no se refresca. Se arregla
    // pasando un momento por Original, como hacerlo a mano en el menu. El aviso de Aroma es
    // ON_ACQUIRED_FOREGROUND; un paron de mas de un segundo cuenta igual, por si no llega.
    if (sLastFrame != 0 && OSGetSystemTime() - sLastFrame > (OSTime) OSTimerClockSpeed) sRecover = RECOVER_FRAMES;

    int32_t mode = EffectiveMode();
    ApplyInterval();
    if (mode == MODE_60) LimitTo60();

    OSTime now = OSGetSystemTime();
    if (sLastFrame == 0) {
        sLastFrame   = now;
        sWindowStart = now;
        return;
    }
    sLastFrame = now;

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
    static const char *const kName[] = {"original", "tope 60", "sin limite"};
    for (int i = 0; i < 3; i++) {
        const FpsStats &s = sStats[i];
        if (s.seconds <= 0.0f) continue;
        Log("resumen [%s]: %.0f s, media %.1f fps, minimo %.1f, maximo %.1f", kName[i], (double) s.seconds,
            (double) (s.frames / s.seconds), (double) s.minWindow, (double) s.maxWindow);
    }
}

// --- menu de configuracion ---

void ModeChanged(ConfigItemMultipleValues *, uint32_t value) {
    sMode = (int32_t) value;
    if (sActive) WUPSStorageAPI::Store(sModeKey, sMode);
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
        static constexpr WUPSConfigItemMultipleValues::ValuePair kModes[] = {
                {MODE_ORIGINAL, "Original (no tocar)"},
                {MODE_60, "Tope de 60 fps"},
                {MODE_UNCAPPED, "Sin limite"},
        };
        if (sIsBotw) {
            root.add(WUPSConfigItemStub::Create("BotW no es compatible: ira acelerado, no se cambia"));
        } else {
            root.add(WUPSConfigItemMultipleValues::CreateFromValue("mode", "Fps de este juego", (int32_t) MODE_ORIGINAL,
                                                                   sMode, kModes, ModeChanged));
        }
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

WUPS_MUST_REPLACE_FOR_PROCESS(GX2SetSwapInterval, WUPS_LOADER_LIBRARY_GX2, GX2SetSwapInterval,
                              WUPS_FP_TARGET_PROCESS_GAME);
WUPS_MUST_REPLACE_FOR_PROCESS(GX2SwapScanBuffers, WUPS_LOADER_LIBRARY_GX2, GX2SwapScanBuffers,
                              WUPS_FP_TARGET_PROCESS_GAME);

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
    for (FpsStats &s : sStats) s.reset();

    if (!sActive) return;

    snprintf(sModeKey, sizeof(sModeKey), "mode_%016llX", (unsigned long long) sTitleId);
    sMode = MODE_ORIGINAL;
    WUPSStorageAPI::GetOrStoreDefault(sModeKey, sMode, (int32_t) MODE_ORIGINAL);
    if (sMode < MODE_ORIGINAL || sMode > MODE_UNCAPPED) sMode = MODE_ORIGINAL;
    WUPSStorageAPI::GetOrStoreDefault("showFps", sShowFps, true);
    WUPSStorageAPI::SaveStorage();

    sNotificationReady = NotificationModule_InitLibrary() == NOTIFICATION_MODULE_RESULT_SUCCESS;

    Log("--- titulo %016llX, modo %d", (unsigned long long) sTitleId, (int) sMode);
}

ON_ACQUIRED_FOREGROUND() {
    sRecover = RECOVER_FRAMES;
}

ON_APPLICATION_REQUESTS_EXIT() {
    WriteStats();
    if (sNotification) {
        NotificationModule_FinishDynamicNotification(sNotification, 0.0f);
        sNotification = 0;
    }
}

ON_APPLICATION_ENDS() {
    WriteStats();
    if (sNotificationReady) {
        NotificationModule_DeInitLibrary();
        sNotificationReady = false;
    }
    sActive = false;
}
