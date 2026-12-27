
#pragma once

#include "esp_err.h"
#include <stdint.h>
#include <stddef.h>

namespace AudioPlayer {

    esp_err_t begin();

    esp_err_t playTone(
        uint32_t frequency,
        uint32_t duration_ms
    );

	esp_err_t playPCM(
		const int16_t *samples,
		size_t count
	);

}
