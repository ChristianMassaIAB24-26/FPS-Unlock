// Ejecuta src/main.cpp (el plugin entero) en Cemu con un Aroma simulado (stubs/): arranque de
// juegos, menu, fotogramas y salida. Escribe el resultado en sd:/fpsplugin.txt.
#include <coreinit/thread.h>
#include <stdio.h>
#include <whb/proc.h>
#include <whb/sdcard.h>

static char sLogPath[256];
#define FPS_LOG_PATH sLogPath

#include <coreinit/title.h>
#include <gx2/swap.h>
#include "entorno.h"

#include "../../src/main.cpp"

static FILE *sOut;
static int sFailures;

static void Check(bool ok, const char *what) {
    fprintf(sOut, "%s %s\n", ok ? "OK   " : "FALLO", what);
    if (!ok) sFailures++;
}

static constexpr uint64_t OTHER_GAME = 0x0005000010101D00ULL;
static constexpr uint64_t BOTW_EUR   = 0x00050000101C9500ULL;
static constexpr uint64_t WIIU_MENU  = 0x0005001010040200ULL;

static void Start(uint64_t title) {
    gTitleId  = title;
    gInterval = 1; // GX2 arranca con intervalo 1
    gNotification.clear();
    plugin_initialize();
    plugin_app_start();
}
static void Quit() {
    plugin_app_requests_exit();
    plugin_app_ends();
}
static void GameSetsInterval(uint32_t n) {
    my_GX2SetSwapInterval(n);
}
static void Frames(int count, float fps) {
    for (int i = 0; i < count; i++) {
        gNow += (OSTime) ((float) OSTimerClockSpeed / fps);
        my_GX2SwapScanBuffers();
    }
}
static void SelectMode(uint32_t mode) {
    ModeChanged(nullptr, mode);
    MenuClosed();
}
static bool Notified(const char *part) {
    return gNotification.find(part) != std::string::npos;
}
static void TestOtherGame() {
    fprintf(sOut, "# juego cualquiera\n");
    gStore.clear();
    Start(OTHER_GAME);
    GameSetsInterval(2);
    Frames(90, 30);
    Check(gInterval == 2, "Original: se respeta el intervalo del juego");
    Check(Notified("30.0 fps | original"), "contador de fps en pantalla");

    SelectMode(MODE_60);
    Frames(1, 30);
    Check(gInterval == 0, "tope 60: sin sincronizacion al fotograma siguiente");
    GameSetsInterval(2);
    Check(gInterval == 0, "tope 60: el juego no puede volver a 2");
    Frames(400, 200); // el juego podria ir a 200
    Check(Notified("59.9 fps | tope 60"), "tope 60: no pasa de 59,94");
    Frames(100, 25);
    Check(Notified("25.0 fps | tope 60"), "tope 60: si el juego da 25, salen 25 (no cae a 20)");
    gSleeps = 0;
    SelectMode(MODE_UNCAPPED);
    Frames(270, 90); // 3 s: la primera ventana del contador aun mezcla fotogramas de 25
    Check(gInterval == 0, "Sin limite: intervalo 0");
    Check(Notified("90.0 fps | sin limite"), "el contador sigue los fps reales");
    Check(gSleeps == 0, "Sin limite: nunca espera");
    SelectMode(MODE_ORIGINAL);
    Frames(1, 30);
    Check(gInterval == 2, "volver a Original restaura el intervalo del juego");

    SelectMode(MODE_60);
    Quit();
    Start(OTHER_GAME);
    GameSetsInterval(2);
    Check(gInterval == 0, "el modo se recuerda al volver a abrir el juego");
    Quit();

    Start(OTHER_GAME + 0x100);
    GameSetsInterval(2);
    Check(gInterval == 2, "otro juego empieza en Original");
    Quit();
}

static void TestGameWithoutSetInterval() {
    fprintf(sOut, "# juego que nunca fija el intervalo\n");
    gStore.clear();
    Start(OTHER_GAME);
    Frames(2, 60);
    SelectMode(MODE_UNCAPPED);
    Frames(2, 60);
    Check(gInterval == 0, "Sin limite: intervalo 0");
    SelectMode(MODE_ORIGINAL);
    Frames(2, 60);
    Check(gInterval == 1, "Original: vuelve al 1 que habia");
    Quit();
}

static void TestBotw() {
    fprintf(sOut, "# BotW\n");
    gStore.clear();
    gStore["mode_00050000101C9500"] = MODE_UNCAPPED;
    Start(BOTW_EUR);
    GameSetsInterval(2);
    Frames(90, 30);
    Check(gInterval == 2, "BotW no se toca, ni con un modo guardado");
    Check(Notified("30.0 fps | original"), "pero se muestran los fps");
    gMenu.clear();
    MenuOpened(0);
    for (const std::string &line : gMenu) fprintf(sOut, "      menu: %s\n", line.c_str());
    Check(gMenu.size() == 2, "menu de BotW: aviso y contador");
    Quit();
}

static void TestHomeMenu() {
    fprintf(sOut, "# vuelta del menu HOME (sin limite)\n");
    gStore.clear();
    gStore["mode_0005000010101D00"] = MODE_UNCAPPED;
    Start(OTHER_GAME);
    GameSetsInterval(2);
    Frames(100, 40);
    Check(gInterval == 0, "sin limite puesto");

    plugin_acquired_foreground();
    Frames(1, 40);
    Check(gInterval == 2, "al volver pasa por Original");
    Frames(RECOVER_FRAMES - 1, 40);
    Check(gInterval == 2, "durante 60 fotogramas");
    Frames(1, 40);
    Check(gInterval == 0, "y vuelve solo a sin limite");

    gNow += OSTimerClockSpeed * 3; // paron sin aviso de Aroma
    Frames(1, 40);
    Check(gInterval == 2, "un paron largo tambien lo repone");
    Frames(RECOVER_FRAMES, 40);
    Check(gInterval == 0, "y vuelve a sin limite");
    Quit();
    Check(sStats[MODE_ORIGINAL].frames == 0, "la reposicion no cuenta en el resumen de Original");
}

static void TestNotAGame() {
    fprintf(sOut, "# menu de Wii U\n");
    gStore.clear();
    gStore["mode_0005001010040200"] = MODE_60;
    Start(WIIU_MENU);
    GameSetsInterval(2);
    Frames(40, 30);
    Check(gInterval == 2 && gNotification.empty(), "fuera de un juego no hace nada");
    Quit();
}

int main() {
    WHBProcInit();
    if (WHBMountSdCard()) {
        char path[256];
        snprintf(path, sizeof(path), "%s/fpsplugin.txt", WHBGetSdCardMountPath());
        snprintf(sLogPath, sizeof(sLogPath), "%s/fpsunlock.log", WHBGetSdCardMountPath());
        remove(sLogPath);
        sOut = fopen(path, "w");
        if (sOut) {
            setvbuf(sOut, nullptr, _IONBF, 0);
            TestOtherGame();
            TestGameWithoutSetInterval();
            TestBotw();
            TestHomeMenu();
            TestNotAGame();
            fprintf(sOut, "FIN fallos=%d\n", sFailures);
        }
        if (sOut) fclose(sOut);
    }
    while (WHBProcIsRunning()) OSSleepTicks(OSMillisecondsToTicks(100));
    WHBProcShutdown();
    return 0;
}
