/**
 * @file filesystem_manager.c
 * @brief SPIFFS filesystem management implementation
 */

#include "filesystem_manager.h"
#include "board_config.h"
#include "esp_log.h"
#include "esp_spiffs.h"
#include <sys/stat.h>
#include <unistd.h>
#include <dirent.h>
#include <string.h>

static const char *TAG = "filesystem";
static bool fs_initialized = false;

esp_err_t filesystem_init(void) {
    if (fs_initialized) {
        ESP_LOGW(TAG, "Filesystem already initialized");
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Initializing SPIFFS");

    esp_vfs_spiffs_conf_t conf = {
        .base_path = SPIFFS_BASE_PATH,
        .partition_label = SPIFFS_PARTITION,
        .max_files = SPIFFS_MAX_FILES,
        .format_if_mount_failed = true
    };

    esp_err_t ret = esp_vfs_spiffs_register(&conf);
    if (ret != ESP_OK) {
        if (ret == ESP_FAIL) {
            ESP_LOGE(TAG, "Failed to mount or format filesystem");
        } else if (ret == ESP_ERR_NOT_FOUND) {
            ESP_LOGE(TAG, "Failed to find SPIFFS partition");
        } else {
            ESP_LOGE(TAG, "Failed to initialize SPIFFS (%s)", esp_err_to_name(ret));
        }
        return ret;
    }

    size_t total = 0, used = 0;
    ret = esp_spiffs_info(SPIFFS_PARTITION, &total, &used);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get SPIFFS partition information (%s)", esp_err_to_name(ret));
        esp_vfs_spiffs_unregister(SPIFFS_PARTITION);
        return ret;
    }

    ESP_LOGI(TAG, "SPIFFS: Total: %d bytes, Used: %d bytes (%.1f%%)", 
             total, used, (float)used / total * 100);

    fs_initialized = true;
    return ESP_OK;
}

esp_err_t filesystem_deinit(void) {
    if (!fs_initialized) {
        ESP_LOGW(TAG, "Filesystem not initialized");
        return ESP_OK;
    }

    esp_err_t ret = esp_vfs_spiffs_unregister(SPIFFS_PARTITION);
    if (ret == ESP_OK) {
        fs_initialized = false;
        ESP_LOGI(TAG, "SPIFFS unmounted");
    } else {
        ESP_LOGE(TAG, "Failed to unmount SPIFFS (%s)", esp_err_to_name(ret));
    }
    return ret;
}

bool filesystem_file_exists(const char *filepath) {
    if (!fs_initialized) {
        ESP_LOGE(TAG, "Filesystem not initialized");
        return false;
    }

    struct stat st;
    return (stat(filepath, &st) == 0);
}

long filesystem_get_file_size(const char *filepath) {
    if (!fs_initialized) {
        ESP_LOGE(TAG, "Filesystem not initialized");
        return -1;
    }

    struct stat st;
    if (stat(filepath, &st) != 0) {
        ESP_LOGE(TAG, "Failed to stat file: %s", filepath);
        return -1;
    }

    return st.st_size;
}

int filesystem_read_file(const char *filepath, uint8_t *buffer, size_t buffer_size) {
    if (!fs_initialized) {
        ESP_LOGE(TAG, "Filesystem not initialized");
        return -1;
    }

    if (buffer == NULL) {
        ESP_LOGE(TAG, "Buffer is NULL");
        return -1;
    }

    FILE *f = fopen(filepath, "rb");
    if (f == NULL) {
        ESP_LOGE(TAG, "Failed to open file for reading: %s", filepath);
        return -1;
    }

    size_t bytes_read = fread(buffer, 1, buffer_size, f);
    fclose(f);

    if (bytes_read == 0) {
        ESP_LOGE(TAG, "Failed to read file: %s", filepath);
        return -1;
    }

    ESP_LOGI(TAG, "Read %d bytes from %s", bytes_read, filepath);
    return bytes_read;
}

esp_err_t filesystem_write_file(const char *filepath, const uint8_t *data, size_t size) {
    if (!fs_initialized) {
        ESP_LOGE(TAG, "Filesystem not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    if (data == NULL) {
        ESP_LOGE(TAG, "Data is NULL");
        return ESP_ERR_INVALID_ARG;
    }

    FILE *f = fopen(filepath, "wb");
    if (f == NULL) {
        ESP_LOGE(TAG, "Failed to open file for writing: %s", filepath);
        return ESP_FAIL;
    }

    size_t bytes_written = fwrite(data, 1, size, f);
    fclose(f);

    if (bytes_written != size) {
        ESP_LOGE(TAG, "Failed to write complete file: %s (wrote %d of %d bytes)", 
                 filepath, bytes_written, size);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Wrote %d bytes to %s", bytes_written, filepath);
    return ESP_OK;
}

esp_err_t filesystem_delete_file(const char *filepath) {
    if (!fs_initialized) {
        ESP_LOGE(TAG, "Filesystem not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    if (unlink(filepath) != 0) {
        ESP_LOGE(TAG, "Failed to delete file: %s", filepath);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Deleted file: %s", filepath);
    return ESP_OK;
}

esp_err_t filesystem_get_usage(size_t *total_bytes, size_t *used_bytes) {
    if (!fs_initialized) {
        ESP_LOGE(TAG, "Filesystem not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    size_t total = 0, used = 0;
    esp_err_t ret = esp_spiffs_info(SPIFFS_PARTITION, &total, &used);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get SPIFFS info (%s)", esp_err_to_name(ret));
        return ret;
    }

    if (total_bytes != NULL) {
        *total_bytes = total;
    }
    if (used_bytes != NULL) {
        *used_bytes = used;
    }

    return ESP_OK;
}

esp_err_t filesystem_list_files(void) {
    if (!fs_initialized) {
        ESP_LOGE(TAG, "Filesystem not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    DIR *dir = opendir(SPIFFS_BASE_PATH);
    if (dir == NULL) {
        ESP_LOGE(TAG, "Failed to open directory: %s", SPIFFS_BASE_PATH);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Files in %s:", SPIFFS_BASE_PATH);
    struct dirent *entry;
    int file_count = 0;
    
    while ((entry = readdir(dir)) != NULL) {
        char filepath[512];
        snprintf(filepath, sizeof(filepath), "%s/%s", SPIFFS_BASE_PATH, entry->d_name);
        
        struct stat st;
        if (stat(filepath, &st) == 0) {
            ESP_LOGI(TAG, "  %s (%ld bytes)", entry->d_name, st.st_size);
            file_count++;
        }
    }

    closedir(dir);
    ESP_LOGI(TAG, "Total files: %d", file_count);
    
    return ESP_OK;
}
