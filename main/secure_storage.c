#include <string.h> //strncpy(), memcmp()
#include "nvs_flash.h" //nvs functions
#include "esp_log.h"
#include "esp_err.h" //idf error type
#include "device_config.h" //constant & literal macros

static const char *TAG = "SECURE_STORAGE";

//TODO: enable NVS_ENCRYPTION macro in menuconfig and use secure functions, assert or warning if not enabled

/* Register default NVS partition */
esp_err_t init_secure_storage() {
    ESP_LOGD(TAG, "Calling init_secure_storage()");
    
    //Initialize NVS, erase if necessary
    ESP_LOGD(TAG, "init_secure_storage(): using default partition");
    
    //Try erasing the default partition if some errors come up
    if (nvs_flash_init() == (ESP_ERR_NVS_NO_FREE_PAGES || ESP_ERR_NVS_NEW_VERSION_FOUND)) {
        ESP_LOGW(TAG, "init_secure_storage(): Flash full or data corrupted, erasing...");
        if(nvs_flash_erase() != ESP_OK) {
            ESP_LOGE(TAG, "init_secure_storage(): Failed to erase flash");
            return ESP_FAIL;
        }
        //Retry initialization after erase
        if (nvs_flash_init() != ESP_OK) {
            ESP_LOGE(TAG, "init_secure_storage(): Failed to initialize flash, giving up");
            return ESP_FAIL;
        }
    }
    return ESP_OK;
}

/* Deinit default NVS partition */
esp_err_t deinit_secure_storage() {
    if(nvs_flash_deinit() != ESP_OK){
        ESP_LOGW(TAG, "set_secure_storage(): Flash already deinitialized");
        return ESP_FAIL; //TODO: ESP_ERR_INVALID_STATE?
    }
    return ESP_OK;
}

/* Universal function to retrieve data from encrypted NVS, blob & string mode selectable */
esp_err_t get_secure_storage(const char* namespace, const char* key, void* out_value, size_t* length, bool is_string) {
    ESP_LOGD(TAG, "Calling get_secure_storage()");

    //Open a read handle for our specified namespace
    nvs_handle_t nvs_handle;
    if (nvs_open(namespace, NVS_READONLY, &nvs_handle) != ESP_OK) {
        ESP_LOGE(TAG, "get_secure_storage(): Failed to open flash namespace");
        return ESP_ERR_NOT_FOUND;
    }

    /* Decision on string/blob datatype */
    //Retrieve string
    if (is_string) {
        //Get string length first, create proper sized buffer and also check for any occuring errors
        if (nvs_get_str(nvs_handle, key, NULL, length) == ESP_OK) { 
            *length += 1;  // Include space for null terminator
            char* buffer = (char*) malloc(*length);
            if (buffer == NULL) {
                ESP_LOGE(TAG, "get_secure_storage(): Failed to allocate memory for data read");
                nvs_close(nvs_handle);
                return ESP_FAIL;
            }
            //Retrieve actual string, then clean up buffer
            if (nvs_get_str(nvs_handle, key, buffer, length) == ESP_OK) {
                strncpy((char*) out_value, buffer, *length);
                ESP_LOGD(TAG, "get_secure_storage(): Successful data read at key: %s", key);
            }
            else {
                free(buffer);
                nvs_close(nvs_handle);
                ESP_LOGE(TAG, "get_secure_storage(): Failed to read data");
                return ESP_FAIL;
            }
            free(buffer);
        }
    }
    //Retrieve blob
    else {
        //Get blob length first and check for any occuring errors
        if (nvs_get_blob(nvs_handle, key, NULL, length) == ESP_OK) {
            if (nvs_get_blob(nvs_handle, key, out_value, length) != ESP_OK) {
                ESP_LOGE(TAG, "get_secure_storage(): Failed to read data");
                nvs_close(nvs_handle);
                return ESP_FAIL;
            }
            else {
                ESP_LOGD(TAG, "get_secure_storage(): Successful data read at key: %s", key);
            }
        }
        else {
            ESP_LOGE(TAG, "get_secure_storage(): Failed to get data length");
            nvs_close(nvs_handle);
            return ESP_FAIL;
        }
    }

    //Close the handle opened before
    nvs_close(nvs_handle);
    ESP_LOGD(TAG, "get_secure_storage(): Data read from flash successful");

    return ESP_OK;
}

/* Universal function to store a value to encrypted NVS, blob & string mode selectable */
esp_err_t set_secure_storage(const char* namespace, const char* key, const void* value, size_t length, bool is_string) {
    ESP_LOGD(TAG, "Calling set_secure_storage()");

    //Open a handle for our specified namespace
    nvs_handle_t nvs_handle;
    if (nvs_open(namespace, NVS_READWRITE, &nvs_handle) != ESP_OK) {
        ESP_LOGE(TAG, "set_secure_storage(): Failed to open flash namespace");
        return ESP_FAIL;
    }

    //Take care of storing either a string or a blob
    if (is_string) {
        if(nvs_set_str(nvs_handle, key, (const char*)value) != ESP_OK){
            nvs_close(nvs_handle);
            ESP_LOGE(TAG, "set_secure_storage(): Failed to queue data to be stored at key: %s", key);
            return ESP_FAIL;
        }
    } 
    else {
        if(nvs_set_blob(nvs_handle, key, value, length) != ESP_OK){
            nvs_close(nvs_handle);
            ESP_LOGE(TAG, "set_secure_storage(): Failed to queue data to be stored at key: %s", key);
            return ESP_FAIL;
        }
    }
    ESP_LOGD(TAG, "set_secure_storage(): Data queued to be stored at key: %s", key);

    //Commit prior changes to data
    if (nvs_commit(nvs_handle)!= ESP_OK) {
        nvs_close(nvs_handle);
        ESP_LOGE(TAG, "set_secure_storage(): Failed to save data to flash");
        return ESP_FAIL;
    }
    ESP_LOGD(TAG, "set_secure_storage(): Data saved to flash successfully");
    
    //Close the handle opened before
    nvs_close(nvs_handle);

    //Retrieve and compare with original value right after commit to verify, 
    void* retrieved_value = malloc(length); //TODO: is length OK as is?
    if (retrieved_value == NULL) {
        ESP_LOGE(TAG, "set_secure_storage(): Failed to allocate memory for verification");
        return ESP_FAIL;
    }
    if (get_secure_storage(J_ROOT_OBJ_KEY_STR, key, retrieved_value, &length, is_string) != ESP_OK || memcmp(value, retrieved_value, length) != 0) {
        ESP_LOGE(TAG, "set_secure_storage(): Failed to verify data saved to flash");
        free(retrieved_value);
        return ESP_FAIL;
    }

    //Clean up
    free(retrieved_value);
    ESP_LOGD(TAG, "set_secure_storage(): Data saved to flash verified successfully");
    return ESP_OK;
}
