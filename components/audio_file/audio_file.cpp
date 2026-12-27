#include "audio_file.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <dirent.h>
#include <vector>
#include "esp_heap_caps.h"
#include "esp_littlefs.h"
#include "esp_log.h"

// Solo para las pruebas del modulo en Linux se puede cambiar la ruta.
#ifndef ROBOTVOICE_AUDIO_ROOT
#define ROBOTVOICE_AUDIO_ROOT "/littlefs"
#endif

namespace AudioFile {
namespace {
constexpr char TAG[] = "AudioFile";
constexpr char ROOT[] = ROBOTVOICE_AUDIO_ROOT;
constexpr char TEMP[] = ROBOTVOICE_AUDIO_ROOT "/.audio_tmp.wav";
constexpr char PARTITION[] = "littlefs";
constexpr size_t HEADER_SIZE = 44;
constexpr size_t RESERVE = 64 * 1024;
constexpr uint32_t MAX_ID = 99999999;
constexpr size_t PATH_SIZE = sizeof(ROOT) + 32;

std::vector<uint32_t> ids; // ascendente: antiguo -> nuevo
size_t selected = 0;
bool ready = false;

void pathFor(uint32_t id, char (&path)[PATH_SIZE]) {
    snprintf(path, sizeof(path), "%s/audio_%08lu.wav", ROOT,
             static_cast<unsigned long>(id));
}

uint32_t parseName(const char* name) {
    if (strlen(name) != 18 || strncmp(name, "audio_", 6) ||
        strcmp(name + 14, ".wav")) return 0;
    uint32_t v = 0;
    for (int i = 6; i < 14; ++i) {
        if (name[i] < '0' || name[i] > '9') return 0;
        v = v * 10 + static_cast<uint32_t>(name[i] - '0');
    }
    return v;
}

void put16(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v);
    p[1] = static_cast<uint8_t>(v >> 8);
}
void put32(uint8_t* p, uint32_t v) {
    for (int i = 0; i < 4; ++i) p[i] = static_cast<uint8_t>(v >> (8 * i));
}
uint16_t get16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (uint16_t(p[1]) << 8));
}
uint32_t get32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) |
           (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

void makeHeader(uint8_t* h, size_t samples) {
    const uint32_t bytes = static_cast<uint32_t>(samples * sizeof(int16_t));
    memset(h, 0, HEADER_SIZE);
    memcpy(h, "RIFF", 4);
    put32(h + 4, 36 + bytes);
    memcpy(h + 8, "WAVEfmt ", 8);
    put32(h + 16, 16);
    put16(h + 20, 1); // PCM
    put16(h + 22, 1); // mono
    put32(h + 24, SAMPLE_RATE);
    put32(h + 28, SAMPLE_RATE * 2);
    put16(h + 32, 2);
    put16(h + 34, 16);
    memcpy(h + 36, "data", 4);
    put32(h + 40, bytes);
}

// Valida el formato WAV canonico generado por este modulo.
// Si es valido, deja el cursor justo al inicio del PCM.
bool readHeader(FILE* f, size_t& samples) {
    uint8_t h[HEADER_SIZE];
    if (fread(h, 1, sizeof(h), f) != sizeof(h)) return false;
    const uint32_t bytes = get32(h + 40);
    if (memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVEfmt ", 8) ||
        memcmp(h + 36, "data", 4) || get32(h + 16) != 16 ||
        get16(h + 20) != 1 || get16(h + 22) != 1 ||
        get32(h + 24) != SAMPLE_RATE || get32(h + 28) != SAMPLE_RATE * 2 ||
        get16(h + 32) != 2 || get16(h + 34) != 16 ||
        bytes == 0 || (bytes & 1) || bytes > MAX_SAMPLES * 2 ||
        get32(h + 4) != 36 + bytes) return false;
    if (fseek(f, 0, SEEK_END) != 0) return false;
    if (ftell(f) != static_cast<long>(HEADER_SIZE + bytes)) return false;
    if (fseek(f, HEADER_SIZE, SEEK_SET) != 0) return false;
    samples = bytes / 2;
    return true;
}

bool validFile(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    size_t n = 0;
    const bool ok = readHeader(f, n);
    fclose(f);
    return ok;
}

void logSelected() {
    if (ids.empty()) {
        ESP_LOGI(TAG, "Sin grabaciones");
        return;
    }
    ESP_LOGI(TAG, "Seleccion: %u/%u (audio_%08lu.wav)",
             static_cast<unsigned>(ids.size() - selected),
             static_cast<unsigned>(ids.size()),
             static_cast<unsigned long>(ids[selected]));
}

bool removeOldest() {
    if (ids.empty()) return false;
    char path[PATH_SIZE];
    pathFor(ids.front(), path);
    if (remove(path) != 0) {
        ESP_LOGE(TAG, "No se pudo eliminar %s (errno=%d)", path, errno);
        return false;
    }
    ESP_LOGI(TAG, "Eliminado el mas antiguo: %s", path);
    ids.erase(ids.begin());
    if (selected > 0) --selected;
    if (ids.empty()) selected = 0;
    return true;
}

bool cleanTemp() {
    if (remove(TEMP) == 0 || errno == ENOENT) return true;
    ESP_LOGE(TAG, "No se pudo limpiar archivo temporal (errno=%d)", errno);
    return false;
}

// Cierra y verifica el temporal antes de publicarlo como definitivo.
bool writeTemp(const int16_t* pcm, size_t samples) {
    FILE* f = fopen(TEMP, "wb");
    if (!f) return false;
    uint8_t h[HEADER_SIZE];
    makeHeader(h, samples);
    bool ok = fwrite(h, 1, sizeof(h), f) == sizeof(h);
    // ESP32-S3 es little-endian; los datos PCM ya tienen el orden WAV.
    constexpr size_t BLOCK = 2048;
    for (size_t offset = 0; ok && offset < samples;) {
        const size_t n = std::min(BLOCK, samples - offset);
        ok = fwrite(pcm + offset, sizeof(int16_t), n, f) == n;
        offset += n;
    }
    if (fflush(f) != 0) ok = false;
    if (fclose(f) != 0) ok = false;
    if (ok) ok = validFile(TEMP);
    if (!ok) {
        ESP_LOGE(TAG, "Escritura temporal no completada");
        cleanTemp();
    }
    return ok;
}

bool hasSpace(size_t required, bool& enough, size_t* freeBytes = nullptr) {
    size_t total = 0, used = 0;
    esp_err_t r = esp_littlefs_info(PARTITION, &total, &used);
    if (r != ESP_OK || used > total) {
        ESP_LOGE(TAG, "No se pudo consultar espacio LittleFS");
        return false;
    }
    if (freeBytes) *freeBytes = total - used;
    enough = total - used >= required + RESERVE;
    return true;
}
} // namespace

esp_err_t begin() {
    ready = false;
    ids.clear();
    selected = 0;
    DIR* dir = opendir(ROOT);
    if (!dir) {
        ESP_LOGE(TAG, "No se pudo abrir %s", ROOT);
        return ESP_FAIL;
    }

    // Se conservan los archivos ajenos al modulo y los WAV invalidos.
    bool scanOk = true;
    for (;;) {
        errno = 0;
        dirent* entry = readdir(dir);
        if (!entry) {
            if (errno != 0) scanOk = false;
            break;
        }
        const uint32_t id = parseName(entry->d_name);
        if (!id) continue;
        char path[PATH_SIZE];
        pathFor(id, path);
        if (validFile(path)) ids.push_back(id);
        else ESP_LOGW(TAG, "Archivo invalido, omitido: %s", path);
    }
    closedir(dir);
    if (!scanOk || !cleanTemp()) return ESP_FAIL;
    std::sort(ids.begin(), ids.end());

    // Si se interrumpio la energia luego de publicar el noveno WAV
    // pero antes de borrar el antiguo, se termina esa operacion.
    while (ids.size() > MAX_FILES) {
        if (!removeOldest()) return ESP_FAIL;
    }

    if (!ids.empty()) selected = ids.size() - 1;
    ready = true;
    ESP_LOGI(TAG, "Recuperados %u audios persistentes",
             static_cast<unsigned>(ids.size()));
    logSelected();
    return ESP_OK;
}

esp_err_t save(const int16_t* pcm, size_t samples) {
    if (!ready) return ESP_ERR_INVALID_STATE;
    if (!pcm || !samples || samples > MAX_SAMPLES) return ESP_ERR_INVALID_ARG;
    if (!cleanTemp()) return ESP_FAIL;

    // Busca identificador sin sobrescribir un archivo existente,
    // incluso si era un WAV invalido omitido al iniciar.
    uint32_t id = ids.empty() ? 1 : ids.back() + 1;
    char dest[PATH_SIZE];
    while (id <= MAX_ID) {
        pathFor(id, dest);
        FILE* existing = fopen(dest, "rb");
        if (!existing) {
            if (errno != ENOENT) return ESP_FAIL;
            break;
        }
        fclose(existing);
        ++id;
    }
    if (id > MAX_ID) return ESP_ERR_INVALID_STATE;

    // Si un borrado previo fallo, intenta restablecer el limite.
    while (ids.size() > MAX_FILES) {
        if (!removeOldest()) return ESP_FAIL;
    }

    const size_t bytes = HEADER_SIZE + samples * sizeof(int16_t);
    bool enough = false;
    size_t available = 0;
    if (!hasSpace(bytes, enough, &available)) return ESP_FAIL;

    if (!enough) {
        if (ids.size() != MAX_FILES) {
            ESP_LOGE(TAG, "Espacio insuficiente; no se borra ningun audio");
            return ESP_ERR_NO_MEM;
        }
        // Evita borrar si aun liberando el mas antiguo no alcanzaria
        // el espacio (por ejemplo, otros archivos ocupan la particion).
        char oldest[PATH_SIZE];
        pathFor(ids.front(), oldest);
        FILE* old = fopen(oldest, "rb");
        if (!old) return ESP_FAIL;
        size_t oldSamples = 0;
        const bool oldValid = readHeader(old, oldSamples);
        fclose(old);
        if (!oldValid) return ESP_FAIL;
        if (available + HEADER_SIZE + oldSamples * 2 < bytes + RESERVE) {
            ESP_LOGE(TAG, "Espacio insuficiente incluso liberando el antiguo");
            return ESP_ERR_NO_MEM;
        }
        // Un noveno WAV completo puede no caber como temporal.
        // Solo se libera la grabacion mas antigua.
        ESP_LOGW(TAG, "Liberando el mas antiguo antes de escribir");
        if (!removeOldest()) return ESP_FAIL;
        if (!hasSpace(bytes, enough) || !enough) return ESP_ERR_NO_MEM;
    }

    if (!writeTemp(pcm, samples)) return ESP_FAIL;
    if (rename(TEMP, dest) != 0) {
        ESP_LOGE(TAG, "No se pudo publicar el WAV (errno=%d)", errno);
        cleanTemp();
        return ESP_FAIL;
    }
    ids.push_back(id);
    selected = ids.size() - 1;
    // Si cabia el temporal, se conserva el antiguo hasta aqui.
    if (ids.size() > MAX_FILES && !removeOldest()) {
        ESP_LOGW(TAG, "Nuevo WAV guardado; falta retirar el mas antiguo");
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "Guardado: %s | %.2f s | %u bytes", dest,
             double(samples) / SAMPLE_RATE, static_cast<unsigned>(bytes));
    logSelected();
    return ESP_OK;
}

bool previous() {
    if (!ready || ids.empty()) return false;
    if (selected == 0) selected = ids.size() - 1;
    else --selected;
    logSelected();
    return true;
}

size_t count() { return ids.size(); }
size_t selectedPosition() { return ids.empty() ? 0 : ids.size() - selected; }
uint32_t selectedId() { return ids.empty() ? 0 : ids[selected]; }

esp_err_t loadSelected(int16_t** pcm, size_t* samples) {
    if (!pcm || !samples) return ESP_ERR_INVALID_ARG;
    *pcm = nullptr;
    *samples = 0;
    if (!ready) return ESP_ERR_INVALID_STATE;
    if (ids.empty()) return ESP_ERR_NOT_FOUND;
    char path[PATH_SIZE];
    pathFor(ids[selected], path);
    FILE* f = fopen(path, "rb");
    if (!f) return ESP_FAIL;
    size_t n = 0;
    if (!readHeader(f, n)) {
        fclose(f);
        ESP_LOGE(TAG, "WAV invalido: %s", path);
        return ESP_FAIL;
    }
    auto* buffer = static_cast<int16_t*>(heap_caps_malloc(
        n * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!buffer) {
        fclose(f);
        return ESP_ERR_NO_MEM;
    }
    size_t got = fread(buffer, sizeof(int16_t), n, f);
    fclose(f);
    if (got != n) {
        free(buffer);
        return ESP_FAIL;
    }
    *pcm = buffer;
    *samples = n;
    ESP_LOGI(TAG, "Cargado: %s | %.2f segundos", path, double(n) / SAMPLE_RATE);
    return ESP_OK;
}
} // namespace AudioFile
