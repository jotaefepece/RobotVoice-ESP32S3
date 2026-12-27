
#include "storage.h"
#include "nvs_flash.h"
#include "esp_littlefs.h"
#include "esp_log.h"
#include "nvs.h"
#include <cstdio>
#include <cstring>

static const char *TAG = "Storage";

namespace Storage {
	//function de prueba nvs agregada
	esp_err_t testNVS()
{
    nvs_handle_t handle;

    esp_err_t err = nvs_open(
        "robotvoice",
        NVS_READWRITE,
        &handle
    );

    if (err != ESP_OK) {
        return err;
    }

    uint32_t counter = 0;

    err = nvs_get_u32(handle, "boot_count", &counter);

    if (err == ESP_ERR_NVS_NOT_FOUND) {
        counter = 0;
    } else if (err != ESP_OK) {
        nvs_close(handle);
        return err;
    }

    counter++;

    err = nvs_set_u32(handle, "boot_count", counter);

    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }

    nvs_close(handle);

    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Contador NVS: %lu",
                 (unsigned long)counter);
    }

    return err;
}
// hasta esta parte function agregada
    esp_err_t initNVS()
    {
        esp_err_t err = nvs_flash_init();

        if (err == ESP_OK) {
            ESP_LOGI(TAG, "NVS inicializada correctamente");
        }

        return err;
    }

    esp_err_t initLittleFS()
    {
        esp_vfs_littlefs_conf_t conf = {};

        conf.base_path = "/littlefs";
        conf.partition_label = "littlefs";
        //para formatear en true. formateado poner false
        conf.format_if_mount_failed = false;

        esp_err_t err = esp_vfs_littlefs_register(&conf);

        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Error al montar LittleFS");
            return err;
        }

        size_t total = 0;
        size_t used = 0;

        err = esp_littlefs_info("littlefs", &total, &used);

        if (err != ESP_OK) {
            return err;
        }

        ESP_LOGI(TAG, "LittleFS montado correctamente");
        ESP_LOGI(TAG, "Capacidad: %zu bytes", total);
        ESP_LOGI(TAG, "Utilizado: %zu bytes", used);
        ESP_LOGI(TAG, "Disponible: %zu bytes", total - used);

        return ESP_OK;
    }

    esp_err_t begin()
    {
        esp_err_t err = initNVS();

        if (err != ESP_OK) {
            return err;
        }

        return initLittleFS();
    }

    esp_err_t test()
    {
        const char *path = "/littlefs/test.txt";
        const char *message = "RobotVoice Storage OK";

        char buffer[64] = {};

        FILE *file = fopen(path, "r");

        if (file == nullptr) {

            ESP_LOGI(TAG, "Creando archivo de prueba");

            file = fopen(path, "w");

            if (file == nullptr) {
                return ESP_FAIL;
            }

            int written = fputs(message, file);
            int closed = fclose(file);

            if (written == EOF || closed != 0) {
                return ESP_FAIL;
            }

            ESP_LOGI(TAG, "Escritura correcta");

            file = fopen(path, "r");

            if (file == nullptr) {
                return ESP_FAIL;
            }

        } else {

            ESP_LOGI(TAG, "Archivo persistente encontrado");
        }

        bool read_ok = fgets(buffer, sizeof(buffer), file)
                       != nullptr;

        fclose(file);

        if (!read_ok || strcmp(buffer, message) != 0) {
            ESP_LOGE(TAG, "Error de integridad");
            return ESP_FAIL;
        }

        ESP_LOGI(TAG, "Contenido: %s", buffer);
        ESP_LOGI(TAG, "Test LittleFS exitoso");

        return ESP_OK;
    }

}


