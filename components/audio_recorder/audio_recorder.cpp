
#include "audio_recorder.h"
#include "board_config.h"
#include <cmath>
#include "driver/i2s_std.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

static const char *TAG = "AudioRecorder";

static constexpr uint32_t SAMPLE_RATE = 16000;

// Configuracion de deteccion de voz

static constexpr uint32_t MAX_RECORD_MS = 30000;

static constexpr uint32_t INITIAL_WAIT_MS = 5000;

static constexpr uint32_t SILENCE_MS = 2000;

static constexpr uint32_t FRAME_MS = 20;

static constexpr float VOICE_THRESHOLD = 1500.0f;
static constexpr uint32_t MIC_WARMUP_MS = 1000;

static constexpr uint32_t VOICE_CONFIRM_MS = 200;

static constexpr uint32_t VOICE_RESUME_MS = 100;
static i2s_chan_handle_t rx_handle = nullptr;

static int16_t *audio_buffer = nullptr;
static size_t sample_count = 0;

namespace AudioRecorder {

    esp_err_t begin()
    {
        if (rx_handle != nullptr) {
            return ESP_ERR_INVALID_STATE;
        }

        i2s_chan_config_t chan_cfg =
            I2S_CHANNEL_DEFAULT_CONFIG(
                I2S_NUM_0,
                I2S_ROLE_MASTER
            );

        esp_err_t err = i2s_new_channel(
            &chan_cfg,
            nullptr,
            &rx_handle
        );

        if (err != ESP_OK) {
            return err;
        }

        i2s_std_config_t std_cfg = {};

        std_cfg.clk_cfg =
            I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE);

        std_cfg.slot_cfg =
            I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
                I2S_DATA_BIT_WIDTH_32BIT,
                I2S_SLOT_MODE_MONO
            );

        std_cfg.slot_cfg.slot_mask =
            I2S_STD_SLOT_LEFT;

        std_cfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;

        std_cfg.gpio_cfg.bclk =
            (gpio_num_t)BoardConfig::MIC_BCLK;

        std_cfg.gpio_cfg.ws =
            (gpio_num_t)BoardConfig::MIC_WS;

        std_cfg.gpio_cfg.din =
            (gpio_num_t)BoardConfig::MIC_SD;

        std_cfg.gpio_cfg.dout = I2S_GPIO_UNUSED;

        err = i2s_channel_init_std_mode(
            rx_handle,
            &std_cfg
        );

        if (err != ESP_OK) {
            i2s_del_channel(rx_handle);
            rx_handle = nullptr;
            return err;
        }

        ESP_LOGI(TAG, "I2S0 inicializado");

        return ESP_OK;
    }

    void release()
    {
        if (audio_buffer != nullptr) {
            heap_caps_free(audio_buffer);
            audio_buffer = nullptr;
        }

        sample_count = 0;
    }

    esp_err_t record(uint32_t duration_ms)
    {
        if (rx_handle == nullptr) {
            return ESP_ERR_INVALID_STATE;
        }

        if (duration_ms == 0 ||
            duration_ms > 30000) {
            return ESP_ERR_INVALID_ARG;
        }

        release();

        size_t total_samples =
            (uint64_t)SAMPLE_RATE * duration_ms / 1000;

        audio_buffer = (int16_t*)heap_caps_malloc(
            total_samples * sizeof(int16_t),
            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
        );

        if (audio_buffer == nullptr) {
            return ESP_ERR_NO_MEM;
        }

        esp_err_t err = i2s_channel_enable(rx_handle);

        if (err != ESP_OK) {
            release();
            return err;
        }

        constexpr size_t BLOCK_SIZE = 128;

        int32_t raw_buffer[BLOCK_SIZE];

        int32_t peak = 0;

        ESP_LOGI(TAG, "Iniciando grabacion");

        while (sample_count < total_samples) {

            size_t remaining =
                total_samples - sample_count;

            size_t requested =
                remaining > BLOCK_SIZE
                ? BLOCK_SIZE
                : remaining;

            size_t bytes_read = 0;

            err = i2s_channel_read(
                rx_handle,
                raw_buffer,
                requested * sizeof(int32_t),
                &bytes_read,
                1000
            );

            if (err != ESP_OK || bytes_read == 0) {
                i2s_channel_disable(rx_handle);
                release();

                return err == ESP_OK
                    ? ESP_FAIL
                    : err;
            }

            size_t received =
                bytes_read / sizeof(int32_t);

            for (size_t i = 0; i < received; i++) {

                int32_t value = raw_buffer[i] >> 14;

                if (value > 32767) {
                    value = 32767;
                }

                if (value < -32768) {
                    value = -32768;
                }

                audio_buffer[sample_count++] =
                    (int16_t)value;

                int32_t magnitude =
                    value < 0 ? -value : value;

                if (magnitude > peak) {
                    peak = magnitude;
                }
            }
        }

        err = i2s_channel_disable(rx_handle);

        if (err != ESP_OK) {
            release();
            return err;
        }

        ESP_LOGI(TAG, "Grabacion finalizada");

        ESP_LOGI(TAG, "Muestras: %zu", sample_count);

        ESP_LOGI(TAG, "Memoria PCM: %zu bytes",
                 sample_count * sizeof(int16_t));

        ESP_LOGI(TAG, "Amplitud maxima: %ld",
                 (long)peak);

        return ESP_OK;
    }

    const int16_t* getBuffer()
    {
        return audio_buffer;
    }

    size_t getSampleCount()
    {
        return sample_count;
    }

	esp_err_t recordUntilSilence()
{
    if (rx_handle == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }

    constexpr size_t FRAME_SAMPLES =
        SAMPLE_RATE * FRAME_MS / 1000;

    constexpr size_t MAX_SAMPLES =
        SAMPLE_RATE * MAX_RECORD_MS / 1000;

    constexpr size_t SILENCE_FRAMES =
        SILENCE_MS / FRAME_MS;

    constexpr size_t INITIAL_WAIT_FRAMES =
        INITIAL_WAIT_MS / FRAME_MS;
        
    constexpr size_t VOICE_CONFIRM_FRAMES =
    VOICE_CONFIRM_MS / FRAME_MS;

	constexpr size_t VOICE_RESUME_FRAMES =
		VOICE_RESUME_MS / FRAME_MS;
    
    int16_t *new_buffer =
        (int16_t*)heap_caps_malloc(
            MAX_SAMPLES * sizeof(int16_t),
            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
        );

    if (new_buffer == nullptr) {
        return ESP_ERR_NO_MEM;
    }

    esp_err_t err = i2s_channel_enable(rx_handle);

    if (err != ESP_OK) {
        heap_caps_free(new_buffer);
        return err;
    }

    int32_t raw_buffer[FRAME_SAMPLES];
	float dc = 0.0f;
	

	// Estabilizacion del microfono y del filtro DC.
	for (size_t i = 0; i < MIC_WARMUP_MS / FRAME_MS; i++) {

		size_t bytes_read = 0;

		err = i2s_channel_read(
			rx_handle,
			raw_buffer,
			sizeof(raw_buffer),
			&bytes_read,
			1000
		);

		if (err != ESP_OK ||
			bytes_read != sizeof(raw_buffer)) {

			i2s_channel_disable(rx_handle);
			heap_caps_free(new_buffer);

			return err != ESP_OK ? err : ESP_FAIL;
		}

		for (size_t j = 0; j < FRAME_SAMPLES; j++) {

			float value = (float)(raw_buffer[j] >> 14);

			dc += 0.001f * (value - dc);
		}
	}

    size_t captured_samples = 0;
    size_t silent_frames = 0;
    size_t waiting_frames = 0;
    size_t frame_counter = 0;
	size_t voice_frames = 0;
	size_t resume_frames = 0;
	
    bool voice_detected = false;

    const char *reason = "Limite de 30 segundos";

    ESP_LOGI(TAG, "Esperando actividad vocal");

    while (captured_samples + FRAME_SAMPLES
           <= MAX_SAMPLES) {

        size_t bytes_read = 0;

        err = i2s_channel_read(
            rx_handle,
            raw_buffer,
            sizeof(raw_buffer),
            &bytes_read,
            1000
        );

        if (err != ESP_OK ||
            bytes_read != sizeof(raw_buffer)) {

            if (err == ESP_OK) {
                err = ESP_FAIL;
            }

            break;
        }

        float energy = 0.0f;

        for (size_t i = 0; i < FRAME_SAMPLES; i++) {

            float value = (float)(raw_buffer[i] >> 14);

            // Eliminacion de componente continua.
            dc += 0.001f * (value - dc);

            value -= dc;

            if (value > 32767.0f) {
                value = 32767.0f;
            }

            if (value < -32768.0f) {
                value = -32768.0f;
            }

            int16_t pcm = (int16_t)value;

            new_buffer[captured_samples++] = pcm;

            energy += value * value;
        }

        float rms = sqrtf(
            energy / FRAME_SAMPLES
        );

        frame_counter++;

        // Informacion de diagnostico cada 500 ms.
		if (frame_counter <= 25 || frame_counter % 25 == 0) {
            ESP_LOGI(
                TAG,
                "RMS: %.1f | Umbral: %.1f",
                rms,
                VOICE_THRESHOLD
            );
        }

		if (!voice_detected) {

			waiting_frames++;

			if (rms >= VOICE_THRESHOLD) {

				voice_frames++;

				if (voice_frames >= VOICE_CONFIRM_FRAMES) {

					voice_detected = true;
					silent_frames = 0;
					resume_frames = 0;

					ESP_LOGI(TAG, "Voz confirmada");
				}

			} else {

				voice_frames = 0;
			}

			if (!voice_detected &&
				waiting_frames >= INITIAL_WAIT_FRAMES) {

				reason = "Sin actividad vocal";

				break;
			}

		} else {

			silent_frames++;

			if (rms >= VOICE_THRESHOLD) {

				resume_frames++;

				if (resume_frames >= VOICE_RESUME_FRAMES) {

					silent_frames = 0;
				}

			} else {

				resume_frames = 0;
			}

			if (silent_frames >= SILENCE_FRAMES) {

				reason = "Silencio detectado";

				break;
			}
		}


    }

    esp_err_t stop_err =
        i2s_channel_disable(rx_handle);

    if (err != ESP_OK || stop_err != ESP_OK) {

        heap_caps_free(new_buffer);

        return err != ESP_OK ? err : stop_err;
    }

    if (!voice_detected) {

        heap_caps_free(new_buffer);

        ESP_LOGW(TAG, "Grabacion descartada: %s",
                 reason);

        return ESP_ERR_NOT_FOUND;
    }

    // Reemplazar la grabacion anterior solamente
    // cuando existe una nueva grabacion valida.

    release();

    audio_buffer = new_buffer;
    sample_count = captured_samples;

    ESP_LOGI(TAG, "Grabacion finalizada: %s",
             reason);

    ESP_LOGI(TAG, "Duracion: %.2f segundos",
             (float)sample_count / SAMPLE_RATE);

    ESP_LOGI(TAG, "Muestras: %zu", sample_count);

    ESP_LOGI(TAG, "Datos PCM: %zu bytes",
             sample_count * sizeof(int16_t));

    return ESP_OK;
}
}
