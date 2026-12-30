// Ver vfr.h.
#include "vfr.h"

#include <string.h>

namespace {

// Posiciones en palabras de 32 bits respecto a la tabla de punteros.
constexpr int FLAGS          = -7; // byte 1: hay un intervalo impuesto
constexpr int FORCED         = -6; // intervalo impuesto
constexpr int NEXT_RATIO     = -5; // proporcion que se usara en el proximo fotograma
constexpr int INTERVAL       = -4; // en curso (la copia del fotograma anterior va en -3)
constexpr int RATIO          = -2; // en curso (la copia, en -1)
constexpr int INTERVAL_PTRS  = 0;
constexpr int RATIO_PTRS     = 3;
constexpr int VALUES         = 9;  // 2 copias x 4 magnitudes x 3 nucleos
constexpr int VALUE_PTRS     = 33; // 4 magnitudes x 3 nucleos
constexpr int DESIGN_INTERVAL = 45;
constexpr int DESIGN_FPS     = 46;
constexpr int DESIGN_SECONDS = 47;
constexpr int CORES          = 3;

constexpr float REFRESH = 60.0f;

float AsFloat(uint32_t word) {
    float value;
    memcpy(&value, &word, sizeof(value));
    return value;
}

uint32_t AsWord(float value) {
    uint32_t word;
    memcpy(&word, &value, sizeof(word));
    return word;
}

float Clamp(float v, float low, float high) {
    return v < low ? low : (v > high ? high : v);
}

bool PointsToEither(uint32_t word, uint32_t a, uint32_t b) {
    return word == a || word == b;
}

bool HeadMatches(const volatile uint32_t *t, uint32_t addr) {
    for (int core = 0; core < CORES; core++) {
        if (!PointsToEither(t[INTERVAL_PTRS + core], addr + INTERVAL * 4, addr + (INTERVAL + 1) * 4)) return false;
        if (!PointsToEither(t[RATIO_PTRS + core], addr + RATIO * 4, addr + (RATIO + 1) * 4)) return false;
    }
    return true;
}

} // namespace

VfrMatch VfrCheck(const volatile uint32_t *t, uint32_t addr) {
    if (!HeadMatches(t, addr)) return VfrMatch::No;

    for (int i = 0; i < 4 * CORES; i++) {
        uint32_t first = addr + (VALUES + i) * 4;
        if (!PointsToEither(t[VALUE_PTRS + i], first, first + 4 * CORES * 4)) return VfrMatch::Partial;
    }

    uint32_t interval = t[DESIGN_INTERVAL];
    if (interval < 1 || interval > 4 || t[DESIGN_FPS] != 60 / interval) return VfrMatch::Partial;
    float product = AsFloat(t[DESIGN_SECONDS]) * (float) t[DESIGN_FPS];
    if (!(product > 0.999f && product < 1.001f)) return VfrMatch::Partial;
    if (t[INTERVAL] < 1 || t[INTERVAL] > 60) return VfrMatch::Partial;
    return VfrMatch::Full;
}

void VfrClock::attach(volatile uint32_t *table, uint32_t addr) {
    mTable   = table;
    mAddr    = addr;
    mDriving = false;
    mRatio   = 1.0f;
}

uint32_t VfrClock::designFps() const {
    return mTable ? mTable[DESIGN_FPS] : 0;
}

bool VfrClock::drive(float frameSeconds) {
    if (!mTable) return false;
    if (!HeadMatches(mTable, mAddr)) { // el juego ha liberado el objeto
        mTable   = nullptr;
        mDriving = false;
        return false;
    }
    volatile uint8_t *forcedFlag = (volatile uint8_t *) (mTable + FLAGS) + 1;
    float design                 = (float) mTable[DESIGN_FPS];

    if (!mDriving) {
        mGameOverride      = *forcedFlag != 0;
        mGameOverrideValue = mTable[FORCED];
        mOwed              = 0.0f;
        mSmoothed          = 1.0f / design;
        mDriving           = true;
    }

    // Suavizado: el reparto entre fotogramas tiembla, pero el tiempo total avanza igual.
    // Las pausas largas (menu HOME, cargas) no cuentan.
    if (frameSeconds > 0.0f && frameSeconds < 0.25f) mSmoothed += (frameSeconds - mSmoothed) * 0.2f;

    // De 60 a 20 fps, sea cual sea la velocidad de diseno. Por encima de 60 la interfaz, que solo
    // entiende refrescos enteros, iria acelerada.
    float seconds = Clamp(mSmoothed, 1.0f / REFRESH, 1.0f / 20.0f);
    mRatio        = seconds * design;

    // La interfaz avanza segun los refrescos enteros. Se reparten para que la media sea exacta:
    // a 45 fps, por ejemplo, 1, 1, 2, 1, 1, 2...
    mOwed += seconds * REFRESH;
    mInterval = mOwed < 1.5f ? 1 : (uint32_t) (mOwed + 0.5f);
    mOwed -= (float) mInterval;

    // Con el intervalo impuesto igual al que esta en curso, el juego no recalcula la proporcion
    // y usa la que se deja aqui.
    mTable[FORCED]     = mInterval;
    mTable[INTERVAL]   = mInterval;
    mTable[NEXT_RATIO] = AsWord(mRatio);
    *forcedFlag        = 1;
    return true;
}

void VfrClock::release() {
    if (!mTable || !mDriving) return;
    mDriving = false;
    mRatio   = 1.0f;
    if (!HeadMatches(mTable, mAddr)) {
        mTable = nullptr;
        return;
    }
    mTable[NEXT_RATIO] = AsWord((float) mTable[INTERVAL] / (float) mTable[DESIGN_INTERVAL]);
    mTable[FORCED]     = mGameOverrideValue;
    *((volatile uint8_t *) (mTable + FLAGS) + 1) = mGameOverride ? 1 : 0;
}
