#pragma once

#include "esp_err.h"

namespace Storage {

    esp_err_t initNVS();
    esp_err_t initLittleFS();
    esp_err_t begin();
    esp_err_t test();
    esp_err_t testNVS();

}
