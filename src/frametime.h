// Estadisticas de fps.
#pragma once
#include <stdint.h>

// Estadisticas de una sesion, por ventanas de un segundo.
struct FpsStats {
    uint32_t frames;
    float seconds;
    float minWindow;
    float maxWindow;

    void reset() {
        frames    = 0;
        seconds   = 0.0f;
        minWindow = 0.0f;
        maxWindow = 0.0f;
    }

    void addWindow(uint32_t windowFrames, float windowSeconds) {
        if (windowSeconds <= 0.0f) return;
        float fps = (float) windowFrames / windowSeconds;
        frames += windowFrames;
        seconds += windowSeconds;
        if (minWindow == 0.0f || fps < minWindow) minWindow = fps;
        if (fps > maxWindow) maxWindow = fps;
    }
};
