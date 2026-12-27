#include "audio_player.h"
#include "board_config.h"

#include "driver/i2s_std.h"
#include "esp_log.h"

#include <cmath>

static const char *TAG = "AudioPlayer";

static i2s_chan_handle_t tx_handle = nullptr;

static constexpr uint32_t SAMPLE_RATE = 16000;
static constexpr float PI = 3.14159265358979323846f;

namespace AudioPlayer {

    esp_err_t begin()
    {
        if (tx_handle != nullptr) {
            return ESP_ERR_INVALID_STATE;
        }

        i2s_chan_config_t chan_cfg =
            I2S_CHANNEL_DEFAULT_CONFIG(
                I2S_NUM_1,
                I2S_ROLE_MASTER
            );
        //limpieza de buffer al parlante
		chan_cfg.auto_clear = true;
        esp_err_t err = i2s_new_channel(
            &chan_cfg,
            &tx_handle,
            nullptr
        );

        if (err != ESP_OK) {
            return err;
        }

        i2s_std_config_t std_cfg = {};

        std_cfg.clk_cfg =
            I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE);

        std_cfg.slot_cfg =
            I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
                I2S_DATA_BIT_WIDTH_16BIT,
                I2S_SLOT_MODE_STEREO
            );

        std_cfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;

        std_cfg.gpio_cfg.bclk =
            (gpio_num_t)BoardConfig::SPK_BCLK;

        std_cfg.gpio_cfg.ws =
            (gpio_num_t)BoardConfig::SPK_LRC;

        std_cfg.gpio_cfg.dout =
            (gpio_num_t)BoardConfig::SPK_DIN;

        std_cfg.gpio_cfg.din = I2S_GPIO_UNUSED;

        err = i2s_channel_init_std_mode(
            tx_handle,
            &std_cfg
        );

        if (err == ESP_OK) {
            err = i2s_channel_enable(tx_handle);
        }

        if (err != ESP_OK) {
            i2s_del_channel(tx_handle);
            tx_handle = nullptr;
            return err;
        }

        ESP_LOGI(TAG, "I2S1 inicializado");

        return ESP_OK;
    }

    esp_err_t playTone(
        uint32_t frequency,
        uint32_t duration_ms
    )
    {
        if (tx_handle == nullptr) {
            return ESP_ERR_INVALID_STATE;
        }

        if (frequency == 0 ||
            frequency >= SAMPLE_RATE / 2) {
            return ESP_ERR_INVALID_ARG;
        }

        constexpr int BLOCK_SIZE = 128;
        constexpr int AMPLITUDE = 4000;

        int16_t buffer[BLOCK_SIZE * 2];

        uint64_t total_samples =
            (uint64_t)SAMPLE_RATE * duration_ms / 1000;

        float phase = 0.0f;

        float increment =
            2.0f * PI * frequency / SAMPLE_RATE;

        ESP_LOGI(TAG, "Reproduciendo tono: %lu Hz",
                 (unsigned long)frequency);

        while (total_samples > 0) {

            size_t samples =
                total_samples > BLOCK_SIZE
                ? BLOCK_SIZE
                : total_samples;

            for (size_t i = 0; i < samples; i++) {

                int16_t value =
                    (int16_t)(AMPLITUDE * sinf(phase));

                buffer[i * 2] = value;
                buffer[i * 2 + 1] = value;

                phase += increment;

                if (phase >= 2.0f * PI) {
                    phase -= 2.0f * PI;
                }
            }

            size_t written = 0;
            size_t bytes = samples * 2 * sizeof(int16_t);

            esp_err_t err = i2s_channel_write(
                tx_handle,
                buffer,
                bytes,
                &written,
                1000
            );

            if (err != ESP_OK) {
                return err;
            }

            if (written != bytes) {
                return ESP_FAIL;
            }

            total_samples -= samples;
        }

        // Enviar silencio al finalizar.
        int16_t silence[BLOCK_SIZE * 2] = {};

        for (int i = 0; i < 8; i++) {

            size_t written = 0;

            esp_err_t err = i2s_channel_write(
                tx_handle,
                silence,
                sizeof(silence),
                &written,
                1000
            );

            if (err != ESP_OK) {
                return err;
            }

            if (written != sizeof(silence)) {
                return ESP_FAIL;
            }
        }

        ESP_LOGI(TAG, "Tono finalizado");

        return ESP_OK;
    }
    
    //otra function
    esp_err_t playPCM(
    const int16_t *samples,
    size_t count
)
{
    if (tx_handle == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }

    if (samples == nullptr || count == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    constexpr size_t BLOCK_SIZE = 128;

    int16_t stereo_buffer[BLOCK_SIZE * 2];

    size_t position = 0;

    ESP_LOGI(TAG, "Reproduciendo PCM");

    while (position < count) {

        size_t remaining = count - position;

        size_t frames =
            remaining > BLOCK_SIZE
            ? BLOCK_SIZE
            : remaining;

        for (size_t i = 0; i < frames; i++) {

            int16_t value = samples[position + i];

            stereo_buffer[i * 2] = value;
            stereo_buffer[i * 2 + 1] = value;
        }

        size_t bytes =
            frames * 2 * sizeof(int16_t);

        size_t written = 0;

        esp_err_t err = i2s_channel_write(
            tx_handle,
            stereo_buffer,
            bytes,
            &written,
            1000
        );

        if (err != ESP_OK) {
            return err;
        }

        if (written != bytes) {
            return ESP_FAIL;
        }

        position += frames;
    }

    ESP_LOGI(TAG, "Reproduccion PCM finalizada");

    return ESP_OK;
}

}
