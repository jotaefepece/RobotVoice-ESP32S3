
#pragma once

#include "esp_err.h"
#include <stdint.h>
#include <stddef.h>

namespace AudioRecorder {

    esp_err_t begin();

    esp_err_t record(uint32_t duration_ms);
    
    esp_err_t recordUntilSilence();

    const int16_t* getBuffer();

    size_t getSampleCount();

    void release();

}
