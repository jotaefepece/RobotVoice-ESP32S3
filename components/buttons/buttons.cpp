#include "buttons.h"
#include "board_config.h"
#include "driver/gpio.h"
#include "esp_log.h"

namespace Buttons {
namespace {
constexpr char TAG[] = "Buttons";
// TTP223 momentaneo: activo en alto.
const gpio_num_t recPin = static_cast<gpio_num_t>(BoardConfig::TOUCH_1);
const gpio_num_t playPin = static_cast<gpio_num_t>(BoardConfig::TOUCH_2);
const gpio_num_t nextPin = static_cast<gpio_num_t>(BoardConfig::TOUCH_3);
bool prevRec = false, prevPlay = false, prevNext = false;

bool edge(gpio_num_t pin, bool& previous) {
    const bool current = gpio_get_level(pin) != 0;
    const bool pressed = current && !previous;
    previous = current;
    return pressed;
}
}

esp_err_t begin() {
    gpio_config_t config = {};
    config.pin_bit_mask = (1ULL << recPin) | (1ULL << playPin) | (1ULL << nextPin);
    config.mode = GPIO_MODE_INPUT;
    config.pull_up_en = GPIO_PULLUP_DISABLE;
    config.pull_down_en = GPIO_PULLDOWN_ENABLE;
    config.intr_type = GPIO_INTR_DISABLE;
    esp_err_t r = gpio_config(&config);
    if (r != ESP_OK) return r;
    sync();
    ESP_LOGI(TAG, "Tres botones inicializados: GPIO %d, %d, %d",
             int(recPin), int(playPin), int(nextPin));
    return ESP_OK;
}

bool recordPressed() { return edge(recPin, prevRec); }
bool playPressed() { return edge(playPin, prevPlay); }
bool nextPressed() { return edge(nextPin, prevNext); }

void sync() {
    prevRec = gpio_get_level(recPin) != 0;
    prevPlay = gpio_get_level(playPin) != 0;
    prevNext = gpio_get_level(nextPin) != 0;
}
} // namespace Buttons
