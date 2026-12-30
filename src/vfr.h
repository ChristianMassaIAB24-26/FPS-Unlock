// Reloj de paso variable de Breath of the Wild.
//
// El motor del juego ya sabe avanzar a distinta velocidad de fotogramas: un objeto guarda cuantos
// refrescos dura cada imagen y la proporcion respecto a los 30 fps de diseno, y el resto del juego
// multiplica por ella. El juego la calcula en refrescos enteros; aqui se le da la duracion medida.
//
// Solo se escriben datos de ese objeto. No se modifica ninguna instruccion del juego ni se usan
// direcciones fijas: el objeto se reconoce por su forma (18 punteros hacia si mismo).
//
// Sin dependencias de la consola, para poder probarlo aparte (tests/vfr).
#pragma once
#include <stdint.h>

enum class VfrMatch { No,
                      Partial, // se parece, pero no es la disposicion esperada: no se toca
                      Full };

// `table` apunta a la tabla de punteros del objeto, situada en la direccion `addr` de la consola.
// Lee desde VFR_BEFORE bytes antes hasta VFR_AFTER bytes despues.
constexpr uint32_t VFR_BEFORE = 0x1C;
constexpr uint32_t VFR_AFTER  = 0xC0;

// Comprobacion rapida de una sola palabra, para recorrer memoria.
inline bool VfrMayStartAt(uint32_t word, uint32_t addr) {
    uint32_t back = addr - word;
    return back == 0x10 || back == 0x0C;
}
VfrMatch VfrCheck(const volatile uint32_t *table, uint32_t addr);

// Toma el control del reloj del juego y lo devuelve como estaba.
class VfrClock {
public:
    void attach(volatile uint32_t *table, uint32_t addr);
    void detach() { mTable = nullptr; } // sin escribir: el juego ya no existe
    bool attached() const { return mTable != nullptr; }
    bool driving() const { return mDriving; }

    // Una vez por fotograma. Devuelve false si el objeto ha dejado de ser valido.
    bool drive(float frameSeconds);
    void release();

    float ratio() const { return mRatio; }
    uint32_t interval() const { return mInterval; }
    uint32_t designFps() const;

private:
    volatile uint32_t *mTable = nullptr;
    uint32_t mAddr            = 0;
    bool mDriving             = false;
    bool mGameOverride        = false; // el juego ya tenia fijado su intervalo
    uint32_t mGameOverrideValue = 0;
    uint32_t mInterval        = 0;
    float mOwed               = 0.0f; // refrescos pasados que aun no se han repartido
    float mSmoothed           = 0.0f;
    float mRatio              = 1.0f;
};
