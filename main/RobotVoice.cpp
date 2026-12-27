#include <cstdlib>
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "storage.h"
#include "audio_player.h"
#include "audio_recorder.h"
#include "audio_file.h"
#include "buttons.h"

namespace {
constexpr char TAG[] = "RobotVoice";

void waitMs(uint32_t ms) {
    vTaskDelay(pdMS_TO_TICKS(ms));
}

void tone(uint32_t hz, uint32_t ms) {
    AudioPlayer::playTone(hz, ms);
    // Las ultimas muestras pueden seguir en DMA.
    waitMs(200);
}

bool initOK(esp_err_t result, const char* module) {
    if (result == ESP_OK) return true;
    ESP_LOGE(TAG, "No se pudo iniciar %s: %s", module, esp_err_to_name(result));
    return false;
}

void signalError() {
    tone(220, 300);
}

void recordAndSave() {
    ESP_LOGI(TAG, "Prepararse para grabar");
    tone(440, 2000);
    // Se conserva la estabilizacion y la deteccion de silencio
    // que ya estan implementadas dentro de AudioRecorder.
    const esp_err_t err = AudioRecorder::recordUntilSilence();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "No se guardo grabacion: %s", esp_err_to_name(err));
        signalError();
        return;
    }
    const size_t n = AudioRecorder::getSampleCount();
    const esp_err_t saved = AudioFile::save(AudioRecorder::getBuffer(), n);
    AudioRecorder::release();
    if (saved == ESP_OK) {
        ESP_LOGI(TAG, "Grabacion disponible en LittleFS");
        tone(440, 2000);
    } else {
        ESP_LOGE(TAG, "Error guardando audio: %s", esp_err_to_name(saved));
        signalError();
    }
}

void playback() {
    int16_t* pcm = nullptr;
    size_t samples = 0;
    const esp_err_t err = AudioFile::loadSelected(&pcm, &samples);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "No hay audio disponible para reproducir: %s", esp_err_to_name(err));
        signalError();
        return;
    }
    ESP_LOGI(TAG, "Reproduciendo audio seleccionado");
    AudioPlayer::playPCM(pcm, samples);
    waitMs(200);
    free(pcm);
}

void navigate() {
    if (AudioFile::previous()) {
        tone(880, 100);
    } else {
        signalError();
    }
}
}

extern "C" void app_main(void) {
    ESP_LOGI(TAG, "Iniciando RobotVoice");
    if (!initOK(Storage::begin(), "Storage")) return;
    Storage::test();
    Storage::testNVS();

    if (!initOK(AudioFile::begin(), "AudioFile")) return;
    if (!initOK(AudioPlayer::begin(), "AudioPlayer")) return;
    if (!initOK(AudioRecorder::begin(), "AudioRecorder")) return;
    if (!initOK(Buttons::begin(), "Buttons")) return;
    ESP_LOGI(TAG, "Sistema preparado");

    while (true) {
        const bool rec = Buttons::recordPressed();
        const bool play = Buttons::playPressed();
        const bool next = Buttons::nextPressed();
        // Una sola accion a la vez, sin aceptar pulsaciones durante audio.
        if (rec) {
            recordAndSave();
        } else if (play) {
            playback();
        } else if (next) {
            navigate();
        } else {
            waitMs(20);
            continue;
        }
        Buttons::sync();
        ESP_LOGI(TAG, "Sistema en espera");
        waitMs(20);
    }
}
