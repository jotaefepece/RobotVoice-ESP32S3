#pragma once
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

namespace AudioFile {
    constexpr size_t MAX_FILES = 8;
    constexpr uint32_t SAMPLE_RATE = 16000;
    constexpr size_t MAX_SAMPLES = SAMPLE_RATE * 30;

    // Requiere que Storage::begin() haya montado /littlefs.
    esp_err_t begin();
    esp_err_t save(const int16_t* pcm, size_t samples);
    bool previous(); // Mas reciente -> mas antiguo -> mas reciente
    size_t count();
    size_t selectedPosition(); // 1 = el mas reciente; 0 = sin audios
    uint32_t selectedId();

    // Reserva el PCM en PSRAM. Llamar free(pcm) tras reproducir.
    esp_err_t loadSelected(int16_t** pcm, size_t* samples);
}
