// Pruebas de src/vfr.cpp contra un modelo del reloj del juego. Las ejecuta ppc.pl.
// El modelo reproduce el comportamiento documentado del motor, no la memoria de una consola real.
#include "vfr.h"

static volatile uint8_t *const kOut = (volatile uint8_t *) 0xF0000000;
static int sFailures;

static void Print(const char *s) {
    while (*s) *kOut = (uint8_t) *s++;
}
static void PrintInt(int v) {
    if (v < 0) {
        Print("-");
        v = -v;
    }
    if (v >= 10) PrintInt(v / 10);
    *kOut = (uint8_t) ('0' + v % 10);
}
static void Check(bool ok, const char *what) {
    Print(ok ? "OK    " : "FALLO ");
    Print(what);
    Print("\n");
    if (!ok) sFailures++;
}
static bool Near(float a, float b, float tolerance = 0.001f) {
    float d = a - b;
    return d < tolerance && d > -tolerance;
}

union Word {
    uint32_t u;
    float f;
    uint8_t b[4];
};

// El objeto en memoria: 16 palabras de margen, la tabla y 64 mas.
struct Game {
    Word mem[96];
    float now; // proporcion con la que avanza este fotograma
    float ui;  // paso de la interfaz: medio por cada refresco entero

    Word *t() { return mem + 16; }
    uint32_t at(int i) { return (uint32_t) (t() + i); }

    void build() {
        for (Word &w : mem) w.u = 0xDEADBEEF;
        t()[-7].u  = 0;
        t()[-6].u  = 1;
        t()[-5].f  = 1;
        t()[-4].u  = 2;
        t()[-3].u  = 2;
        t()[-2].f  = 1;
        t()[-1].f  = 1;
        for (int c = 0; c < 3; c++) {
            t()[c].u     = at(c == 1 ? -3 : -4); // un nucleo leyendo la copia, como hace el motor
            t()[3 + c].u = at(c == 1 ? -1 : -2);
        }
        for (int i = 0; i < 24; i++) t()[9 + i].f = 1;
        for (int i = 0; i < 12; i++) t()[33 + i].u = at(9 + i + (i % 3 == 1 ? 12 : 0));
        t()[45].u = 2;
        t()[46].u = 30;
        t()[47].f = 1.0f / 30.0f;
        now       = 1;
    }
    // Lo que hace el juego una vez por fotograma con los refrescos enteros que ha contado.
    void update(uint32_t refreshes) {
        t()[-3].u = t()[-4].u;
        t()[-1].f = t()[-2].f;
        if (t()[-7].b[1]) refreshes = t()[-6].u;
        t()[-7].b[0] = 0;
        if (refreshes != 0 && refreshes != t()[-4].u) {
            t()[-4].u    = refreshes;
            t()[-5].f    = (float) refreshes / (float) t()[45].u;
            t()[-7].b[0] = 1;
        }
        t()[-2].f = t()[-5].f;
        now       = t()[-2].f;
        ui        = (float) (t()[-4].u ? t()[-4].u : 1) * 0.5f;
    }
};
static Game g;

static volatile uint32_t *Table() {
    return &g.t()->u;
}

// Velocidad del juego respecto al tiempo real, ya estabilizado. `refreshes`: lo que contaria el juego.
static float sUiSpeed; // lo mismo para la interfaz
static float Speed(VfrClock &clock, float dtA, float dtB, int frames, uint32_t refreshes) {
    for (int i = 0; i < 60; i++) {
        g.update(refreshes);
        clock.drive(i & 1 ? dtB : dtA);
    }
    float real = 0, game = 0, ui = 0;
    for (int i = 0; i < frames; i++) {
        float dt = i & 1 ? dtB : dtA;
        g.update(refreshes);
        game += g.now / 30.0f;
        ui += g.ui / 30.0f;
        real += dt;
        clock.drive(dt);
    }
    sUiSpeed = ui / real;
    return game / real;
}

static void TestRecognition() {
    g.build();
    uint32_t addr = g.at(0);
    Check(VfrMayStartAt(g.t()->u, addr) && VfrCheck(Table(), addr) == VfrMatch::Full, "reconoce el reloj");
    int hits = 0;
    for (int i = -9; i <= 48; i++) {
        if (i != 0 && VfrCheck(Table() + i, addr + i * 4) != VfrMatch::No) hits++;
    }
    Check(hits == 0, "no lo confunde en ninguna posicion cercana");
    Check(VfrCheck(Table(), addr + 0x1000) == VfrMatch::No, "una copia en otra direccion no vale");
    g.t()[40].u += 4;
    Check(VfrCheck(Table(), addr) == VfrMatch::Partial, "un puntero distinto: parecido, no se toca");
    g.build();
    g.t()[46].u = 60;
    Check(VfrCheck(Table(), addr) == VfrMatch::Partial, "velocidad de diseno incoherente: no se toca");
}

static void TestSpeed() {
    static const float kFps[] = {20, 24, 30, 37, 45, 52, 60};
    for (float fps : kFps) {
        g.build();
        VfrClock clock;
        clock.attach(Table(), g.at(0));
        float speed = Speed(clock, 1 / fps, 1 / fps, 120, 1);
        Print("      a ");
        PrintInt((int) fps);
        Print(" fps el juego va al ");
        PrintInt((int) (speed * 1000 + 0.5f));
        Print(" por mil y la interfaz al ");
        PrintInt((int) (sUiSpeed * 1000 + 0.5f));
        Print("\n");
        Check(Near(speed, 1, 0.005f), "velocidad del juego correcta");
        Check(Near(sUiSpeed, 1, 0.01f), "velocidad de la interfaz correcta");
    }
    g.build();
    VfrClock clock;
    clock.attach(Table(), g.at(0));
    Check(Near(Speed(clock, 1 / 60.0f, 1 / 30.0f, 120, 1), 1, 0.01f), "alternando 16 y 33 ms, velocidad correcta");
    Speed(clock, 1 / 60.0f, 1 / 60.0f, 60, 1);
    Check(clock.interval() == 1 && Near(clock.ratio(), 0.5f), "a 60 fps: 1 refresco, proporcion 0,5");
    clock.drive(5.0f);
    Check(Near(clock.ratio(), 0.5f), "una pausa de 5 s no cuenta");
    Speed(clock, 0.1f, 0.1f, 60, 6);
    Check(Near(clock.ratio(), 1.5f), "por debajo de 20 fps no da saltos mayores");
}

static void TestRelease() {
    g.build();
    VfrClock clock;
    clock.attach(Table(), g.at(0));
    g.update(2);
    Check(Near(g.now, 1), "sin tocarlo, 30 fps y proporcion 1");
    Speed(clock, 1 / 60.0f, 1 / 60.0f, 60, 1);
    clock.release();
    Check(!clock.driving() && clock.attached(), "se suelta y se puede volver a usar");
    Check(g.t()[-7].b[1] == 0 && g.t()[-6].u == 1, "el juego recupera su intervalo");
    g.update(2);
    Check(Near(g.now, 1) && g.t()[-4].u == 2, "vuelve a 30 fps y proporcion 1 al fotograma siguiente");

    g.build();
    g.t()[-7].b[1] = 1;
    g.t()[-6].u    = 3;
    g.update(2);
    clock = VfrClock();
    clock.attach(Table(), g.at(0));
    Speed(clock, 1 / 60.0f, 1 / 60.0f, 60, 1);
    clock.release();
    Check(g.t()[-7].b[1] == 1 && g.t()[-6].u == 3, "si el juego tenia uno impuesto, se le devuelve");
    g.update(2);
    Check(Near(g.now, 1.5f), "y vuelve a aplicarlo");
}

static void TestFreed() {
    g.build();
    VfrClock clock;
    clock.attach(Table(), g.at(0));
    clock.drive(1 / 60.0f);
    for (Word &w : g.mem) w.u = 0x12345678;
    bool ok = clock.drive(1 / 60.0f);
    clock.release();
    bool intact = true;
    for (Word &w : g.mem) intact = intact && w.u == 0x12345678;
    Check(!ok && !clock.attached() && intact, "si el juego libera el objeto, no se escribe nada");
}

extern "C" void _start() {
    TestRecognition();
    TestSpeed();
    TestRelease();
    TestFreed();
    Print("FIN fallos=");
    PrintInt(sFailures);
    Print("\n");
    __asm__ volatile("trap");
}
