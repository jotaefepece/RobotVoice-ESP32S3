#pragma once
#include "esp_err.h"

namespace Buttons {
    esp_err_t begin();
    bool recordPressed();
    bool playPressed();
    bool nextPressed();
    void sync();
}
