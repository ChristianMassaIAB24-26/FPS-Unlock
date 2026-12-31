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
    SelectMode(MODE_30);
    Frames(300, 200);
    Check(gInterval == 0 && Notified("30.0 fps | 30 reales"), "30 reales: no pasa de 30");
    Frames(150, 28);
    Check(Notified("28.0 fps | 30 reales"), "30 reales: si el juego da 28, salen 28");
    gSleeps = 0;
    SelectMode(MODE_60_VSYNC);
    Frames(1, 30);
    Check(gInterval == 1, "60 con vsync: intervalo 1 al venir de un modo sin vsync");
    GameSetsInterval(2);
    Check(gInterval == 1, "60 con vsync: el juego no puede volver a 2");
    Frames(150, 60);
    Check(Notified("60.0 fps | 60 con vsync") && gSleeps == 0, "60 con vsync: marca el ritmo la tele, no el temporizador");
    gMenu.clear();
    MenuOpened(0);
    Check(gMenu[0].find("60 fps con vsync") != std::string::npos, "60 con vsync: sale en el menu");
    SelectMode(MODE_ORIGINAL);
    Frames(1, 60);
    Check(gInterval == 2, "60 con vsync: Original restaura el intervalo del juego");
    SelectMode(MODE_60_VSYNC);
    Frames(1, 60);
    Check(gInterval == 1, "60 con vsync: intervalo 1 al venir de Original");
    Quit();
    Start(OTHER_GAME);
    GameSetsInterval(2);
    Check(gInterval == 1 && sMode == MODE_60_VSYNC, "60 con vsync: se recuerda al volver a abrir el juego");
    gSleeps = 0;
    SelectMode(MODE_UNCAPPED);
    Frames(270, 90); // 3 s: la primera ventana del contador aun mezcla fotogramas de 25
    Check(gInterval == 0, "Sin limite: intervalo 0");
    Check(Notified("90.0 fps | sin limite"), "el contador sigue los fps reales");
    Check(gSleeps == 0, "Sin limite: nunca espera");
    SelectMode(MODE_ORIGINAL);
    Frames(1, 30);
    Check(gInterval == 2, "volver a Original restaura el intervalo del juego");

    SelectMode(MODE_30);
    Quit();
    Start(OTHER_GAME);
    GameSetsInterval(2);
    Check(gInterval == 0 && sMode == MODE_30, "el modo se recuerda al volver a abrir el juego");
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

// Un BotW de mentira con lo que se ha visto en el ejecutable v208: la forma de su reloj y el bucle
// con el que espera a que se muestren las imagenes entregadas.
static uint32_t *sTable;
static float sGameSeconds;

static float &F(int i) {
    return *(float *) (sTable + i);
}
static uint8_t &Flag(int i) {
    return ((uint8_t *) (sTable - 7))[i];
}
static void BuildClock(int word) {
    memset(gArena, 0, sizeof(gArena));
    sTable      = gArena + word;
    auto at     = [](int i) { return (uint32_t) (sTable + i); };
    sTable[-6]  = 1;
    F(-5)       = 1;
    sTable[-4]  = sTable[-3] = 2;
    F(-2)       = F(-1) = 1;
    for (int c = 0; c < 3; c++) {
        sTable[c]     = at(-4);
        sTable[3 + c] = at(-2);
    }
    for (int i = 0; i < 24; i++) F(9 + i) = 1;
    for (int i = 0; i < 12; i++) sTable[33 + i] = at(9 + i);
    sTable[45] = 2;
    sTable[46] = 30;
    F(47)      = 1.0f / 30.0f;
}
// Fotogramas del juego: espera a la imagen anterior, avanza su reloj y dibuja (`work` segundos).
// Con `counting`, un juego distinto que solo sigue tras dos esperas de verdad.
static void Play(int count, float work, bool counting = false) {
    static OSTime last;
    for (int i = 0; i < count; i++) {
        uint32_t swaps, flips;
        int waits = gRealWaits;
        do {
            my_GX2WaitForVsync();
            my_GX2GetSwapStatus(&swaps, &flips, nullptr, nullptr);
        } while (counting ? gRealWaits - waits < 2 : flips < swaps);

        OSTime refresh  = gNow / Refresh();
        uint32_t passed = refresh - last;
        last            = refresh;
        if (Flag(1)) passed = sTable[-6];
        if (passed && passed != sTable[-4]) {
            sTable[-4] = passed;
            F(-5)      = (float) passed / (float) sTable[45];
        }
        F(-2) = F(-5);
        sGameSeconds += F(-2) / 30.0f;

        gNow += (OSTime) ((float) OSTimerClockSpeed * work);
        my_GX2SwapScanBuffers();
    }
}
// Velocidad del juego respecto al reloj de la pared, y fps, durante `count` fotogramas.
static float sFps;
static float PlaySpeed(int count, float work, bool counting = false) {
    Play(60, work, counting); // que se estabilice
    OSTime start = gNow;
    float game   = sGameSeconds;
    Play(count, work, counting);
    float real = (float) (gNow - start) / (float) OSTimerClockSpeed;
    sFps       = (float) count / real;
    float speed = (sGameSeconds - game) / real;
    fprintf(sOut, "      %.1f fps, velocidad %.3f\n", (double) sFps, (double) speed);
    return speed;
}
static bool About(float a, float b, float tolerance) {
    return a - b < tolerance && b - a < tolerance;
}

static void TestBotw() {
    fprintf(sOut, "# BotW\n");
    gStore.clear();
    BuildClock(0x2ABCD);
    Start(BOTW_EUR);
    GameSetsInterval(2);
    Check(About(PlaySpeed(60, 0.004f), 1, 0.01f) && About(sFps, 30, 0.5f), "Original: 30 fps a su velocidad");
    Check(gInterval == 2 && !sClock.attached() && !Flag(1), "Original: ni se busca ni se toca nada");
    Check(About(PlaySpeed(60, 0.036f), 1, 0.01f) && About(sFps, 20, 0.5f), "Original: con 36 ms por imagen cae a 20 fps");

    SelectMode(MODE_60);
    Play(5, 0.004f);
    Check(sClock.attached() && gInterval == 0, "al elegir un modo encuentra el reloj, sin reiniciar");
    Check(About(PlaySpeed(300, 0.004f), 1, 0.01f) && About(sFps, 59.94f, 0.5f), "tope 60: 60 fps a su velocidad");
    gRealWaits = 0;
    Play(60, 0.004f);
    Check(gRealWaits == 0, "tope 60: no espera al vsync");
    Check(About(PlaySpeed(300, 0.022f), 1, 0.01f) && About(sFps, 45.4f, 0.5f), "si solo da 45, 45 a su velocidad");
    Check(gStore["botwPending"] == 1, "sesion pendiente de darse por buena");

    SelectMode(MODE_30);
    Check(About(PlaySpeed(300, 0.004f), 1, 0.01f) && About(sFps, 29.97f, 0.1f), "30 reales: 30 fps a su velocidad");
    Check(About(PlaySpeed(300, 0.036f), 1, 0.01f) && About(sFps, 27.8f, 0.2f), "30 reales: con 36 ms por imagen, 27,8 fps a su velocidad");

    SelectMode(MODE_UNCAPPED);
    Check(About(PlaySpeed(600, 0.001f), 1, 0.01f) && About(sFps, 59.94f, 0.5f), "sin limite: en BotW, 60 como mucho");

    plugin_acquired_foreground();
    Play(10, 0.004f);
    Check(!sClock.driving() && gInterval == 2, "vuelta del menu HOME: pasa por Original");
    Play(RECOVER_FRAMES, 0.004f);
    Check(sClock.driving() && gInterval == 0, "y recupera el modo");

    SelectMode(MODE_ORIGINAL);
    Check(About(PlaySpeed(60, 0.004f), 1, 0.01f) && About(sFps, 30, 0.5f), "volver a Original: 30 fps a su velocidad");
    Check(!Flag(1) && gInterval == 2, "y el juego recupera el control");

    SelectMode(MODE_60);
    Play(100, 0.004f);
    gMenu.clear();
    MenuOpened(0);
    for (const std::string &line : gMenu) fprintf(sOut, "      menu: %s\n", line.c_str());
    Check(gMenu.size() == 3, "menu de BotW: modo, estado y contador");
    Check(gMenu[0].find("Tope de 60 fps") != std::string::npos, "el menu ensena el modo elegido");
    Quit();
    Check(gStore["botwPending"] == 0, "salida normal: sesion dada por buena");

    fprintf(sOut, "# un juego con el mismo reloj que espera de otra forma\n");
    BuildClock(0x100);
    Start(BOTW_EUR);
    GameSetsInterval(2);
    Check(About(PlaySpeed(60, 0.004f, true), 1, 0.01f) && About(sFps, 30, 0.5f), "no se cuelga ni se acelera: 30 fps");
    // Cuelgue: el siguiente arranque llega sin haber salido.
    plugin_app_ends();
    gStore["botwPending"] = 1;
    Start(BOTW_EUR);
    Check(sMode == MODE_ORIGINAL && gStore["botwPending"] == 0, "tras un cuelgue, empieza en Original");
    Quit();

    gStore["mode_00050000101C9500"] = MODE_60_VSYNC;
    Start(BOTW_EUR);
    Check(sMode == MODE_ORIGINAL, "60 con vsync no existe en BotW: empieza en Original");
    Quit();

    fprintf(sOut, "# BotW con otra memoria\n");
    BuildClock(0x2ABCD);
    sTable[40] += 4;
    gStore["mode_00050000101C9500"] = MODE_UNCAPPED;
    Start(BOTW_EUR);
    GameSetsInterval(2);
    std::string before((const char *) gArena, sizeof(gArena));
    for (int i = 0; i < 4000; i++) {
        gNow += OSTimerClockSpeed / 30;
        my_GX2SwapScanBuffers();
    }
    Check(memcmp(before.data(), gArena, sizeof(gArena)) == 0 && gInterval == 2, "reloj distinto: no se toca nada");
    Check(sScanPasses == SCAN_PASSES, "y deja de buscar");
    Check(Notified("30.0 fps | original"), "pero se muestran los fps");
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
