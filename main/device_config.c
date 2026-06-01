#include <stdio.h> //file operations
#include <limits.h> //CHAR_MIN/MAX
#include <string.h> //strlen()
#include <sys/stat.h> //POSIX-like stat()
#include "esp_vfs.h" //fsync()
#include "cJSON.h"
#include "esp_log.h"
#include "esp_err.h" //idf error type
#include "secure_storage.h" //NVS I/O operations
#include "device_config.h" //constant & literal macros

static const char *TAG = "DEVICE_CONFIG";

/* Safely check string length up to a predefined maximum length as
 * an strlen_s() replacement since we only have C99 instead of C11 */
static size_t safe_strlen(const char* str, size_t max_len) {
    ESP_LOGD(TAG, "Calling safe_strlen()");
    size_t len = 0;
    while (max_len > 0 && len <= max_len && str[len] != '\0') {
        len++;
    }
    return len;
}

/* return config file size */
static size_t get_cfg_file_sz(const char* filename) {
    ESP_LOGD(TAG, "Calling get_cfg_file_sz()");
    struct stat file_status;
    if (stat(filename, &file_status) != 0) {
        ESP_LOGE(TAG,"get_cfg_file_sz(): Failed to get file metadata");
        return 0;
    }
    return file_status.st_size;
}

/* Function to read the entire configuration file into a string */
//static char* read_cfg_file(const char* filename) {
static char* read_cfg_file(const char* filename, size_t filesize) {
    ESP_LOGD(TAG, "Calling read_cfg_file()");

    FILE* file = fopen(filename, "rb");
    if (file == NULL) {
        ESP_LOGE(TAG, "read_cfg_file(): Failed to open file for reading");
        return NULL;
    }

    //Allocate memory for the file content which must be free'd up after usage
    char* file_content = (char*) malloc(filesize + 1);
    if (file_content == NULL) {
        ESP_LOGE(TAG, "read_cfg_file(): Failed to allocate memory for file content");
        fclose(file);
        return NULL;
    }

    //Read the file content into a memory buffer
    size_t read_size = fread(file_content, 1, filesize, file);
    if (read_size != filesize) {
        ESP_LOGE(TAG, "read_cfg_file(): Failed to read file content");
        free(file_content);
        fclose(file);
        return NULL;
    }
    fclose(file);

    //Null-terminate the string
    file_content[filesize] = '\0';

    ESP_LOGV(TAG, "read_cfg_file(): File content is");
    ESP_LOG_BUFFER_CHAR_LEVEL(TAG, file_content, filesize, ESP_LOG_VERBOSE);
    return file_content;
}

/* Function to secure-wipe the entire configuration file */
static esp_err_t wipe_cfg_file(const char* filename) {
    ESP_LOGD(TAG, "Calling wipe_cfg_file()");

    //adequate up to limitations of a FAT32 fs where file size tested would be 4293999998 bytes max
    size_t filesize = get_cfg_file_sz(filename);
    ESP_LOGD(TAG,"wipe_cfg_file(): File size is %u bytes", filesize);

    //Check size against a limit before opening it
    if (filesize > MAX_CONF_FILE_LENGTH && filesize > 0) {
        ESP_LOGE(TAG, "wipe_cfg_file(): Failed to get file size or is much larger than expected");
        return ESP_FAIL;
    }

    //Open file than wipe sensitive data using a zero-byte filled buffer
    //TODO: replace with pseudo random garbage data instead of zero-bytes?
    FILE* file = fopen(filename, "wb");
    if (file == NULL) {
        ESP_LOGE(TAG, "wipe_cfg_file(): Failed to open file in write mode");
        return ESP_FAIL;
    }
    char* wipe_buffer = (char*) malloc(filesize);
    memset(wipe_buffer, 0, filesize);
    ESP_LOGD(TAG, "wipe_cfg_file(): Purging sensitive data...");
    size_t write_size = fwrite(wipe_buffer, 1, filesize, file);
    if (write_size != filesize) {
        ESP_LOGE(TAG, "wipe_cfg_file(): Failed to fully purge file content");
        free(wipe_buffer);
        fclose(file);
        return ESP_FAIL;
    }

    //Clean up, flush and sync to ensure data is written to the disk
    free(wipe_buffer);
    fflush(file);
    fsync(fileno(file));
    fclose(file);

    //Delete the file after wiping
    if (remove(filename) != 0) {
        ESP_LOGE(TAG, "wipe_cfg_file(): Failed to delete file after purging");
        return ESP_FAIL;
    }

    ESP_LOGD(TAG, "wipe_cfg_file(): Purging sensitive data complete");
    return ESP_OK;
}

/* Try to extract configuration from JSON configuration file and save it to the secure storage */
esp_err_t set_device_conf(const char* filename) {
    ESP_LOGD(TAG, "Calling set_device_conf()");

    //Adequate up to limitations of a FAT32 fs where file size tested would be 4293999998 bytes max
    size_t filesize = get_cfg_file_sz(filename);
    ESP_LOGD(TAG,"set_device_conf(): File size is %u bytes", filesize);

    //Check size against a limit before opening it
    if (filesize > MAX_CONF_FILE_LENGTH && filesize > 0) {
        ESP_LOGE(TAG, "set_device_conf(): Failed to get file size or is much larger than expected");
        return ESP_ERR_NOT_SUPPORTED;
    }

    //Get config file contents
    char* file_content = read_cfg_file(filename, filesize);
    if (file_content == NULL) {
        ESP_LOGE(TAG, "set_device_conf(): Failed to read config file");
        return ESP_ERR_NOT_FOUND;
    }

    //Try to init NVS
    if (init_secure_storage() != ESP_OK) {
        return ESP_FAIL;
    }

    //Try to parse the JSON content which fails if it's not UTF-8 encoded (or at least ISO latin1)
    cJSON* j_cfg_root = cJSON_Parse(file_content);
    if (j_cfg_root == NULL) {
        ESP_LOGE(TAG, "set_device_conf(): Failed to parse config file");
        free(file_content);
        return ESP_ERR_NOT_SUPPORTED;
    }

    //Validate and get 'device_config' object
    cJSON* j_devcfg_obj = cJSON_GetObjectItemCaseSensitive(j_cfg_root, J_ROOT_OBJ_KEY_STR);
    if (j_devcfg_obj == NULL || cJSON_IsObject(j_devcfg_obj) != 1) {
        ESP_LOGE(TAG, "set_device_conf(): No configuration object found or invalid");
        cJSON_Delete(j_cfg_root);
        free(file_content);
        return ESP_ERR_NOT_SUPPORTED;
    }

    //Validate & get 'dev_id'  friendly name string defined by the user
    cJSON* j_dev_id = cJSON_GetObjectItemCaseSensitive(j_devcfg_obj, J_DEV_ID_KEY_STR);
    //avoid getting the whole string length if it's outside of our desired limit
    if (j_dev_id != NULL && cJSON_IsString(j_dev_id) && j_dev_id->valuestring != NULL && safe_strlen(j_dev_id->valuestring, MAX_DEV_ID_LENGTH) <= MAX_DEV_ID_LENGTH && safe_strlen(j_dev_id->valuestring, MAX_DEV_ID_LENGTH) > 0) {
        ESP_LOGD(TAG, "set_device_conf(): Device ID length is %d bytes", safe_strlen(j_dev_id->valuestring, MAX_DEV_ID_LENGTH));
        ESP_LOGV(TAG, "set_device_conf(): Device ID about to be stored is '%s'", cJSON_GetStringValue(j_dev_id));
        //Save device ID string
        if (set_secure_storage(J_ROOT_OBJ_KEY_STR, J_DEV_ID_KEY_STR, cJSON_GetStringValue(j_dev_id), safe_strlen(j_dev_id->valuestring, MAX_DEV_ID_LENGTH) + 1, true) != ESP_OK) {
            deinit_secure_storage();
            cJSON_Delete(j_cfg_root);
            free(file_content);
            return ESP_FAIL;
        }

    }
    else {
        ESP_LOGE(TAG, "set_device_conf(): No device ID found or invalid");
        deinit_secure_storage();
        cJSON_Delete(j_cfg_root);
        free(file_content);
        return ESP_ERR_NOT_SUPPORTED;
    }

    //Validate & get 'master_key' array of integers /w values up to 2^8  
    cJSON* j_mstr_key = cJSON_GetObjectItemCaseSensitive(j_devcfg_obj, J_MKEY_KEY_STR);
    if (j_mstr_key != NULL && cJSON_IsArray(j_mstr_key)) {
        int mstr_key_sz = cJSON_GetArraySize(j_mstr_key);
        //Check key length (AES-256)
        if (mstr_key_sz != MASTER_KEY_LENGTH) {
            ESP_LOGE(TAG, "set_device_conf(): Master key length is %d bytes and is invalid", mstr_key_sz);
            cJSON_Delete(j_cfg_root);
            free(file_content);
            return ESP_ERR_NOT_SUPPORTED;
        }
        ESP_LOGD(TAG, "set_device_conf(): Master key array size is %d bytes", mstr_key_sz);
        char mstr_key_data[MASTER_KEY_LENGTH]; // Array to store the master key

        //Validate (empty, numeric, overflow) then iterate over the master_key array
        for (int i = 0; i < mstr_key_sz; i++) {
            cJSON* mstr_key_itm = cJSON_GetArrayItem(j_mstr_key, i);
            if (mstr_key_itm != NULL && cJSON_IsNumber(mstr_key_itm) && mstr_key_itm->valueint <= CHAR_MAX && mstr_key_itm->valueint >= CHAR_MIN) {
                mstr_key_data[i] = (char)mstr_key_itm->valueint;
            }
            else {
                ESP_LOGE(TAG, "set_device_conf(): No master key found or has invalid elements");
                cJSON_Delete(j_cfg_root);
                free(file_content);
                return ESP_ERR_NOT_SUPPORTED;
            }
        }
        ESP_LOGV(TAG, "set_device_conf(): Master key about to be stored is");
        ESP_LOG_BUFFER_HEX_LEVEL(TAG, mstr_key_data, sizeof(mstr_key_data) / sizeof(mstr_key_data[0]), ESP_LOG_VERBOSE);
        
        //Save master key
        if (set_secure_storage(J_ROOT_OBJ_KEY_STR, J_MKEY_KEY_STR, mstr_key_data, MASTER_KEY_LENGTH, false) != ESP_OK) {
            deinit_secure_storage();
            cJSON_Delete(j_cfg_root);
            free(file_content);
            return ESP_FAIL;
        }

        /* Wipe sensitive config file information after successfully transferring the key
        to the secure NVS partition since we now have data to protect at this point */
        if(wipe_cfg_file(filename) != ESP_OK){
            cJSON_Delete(j_cfg_root);
            free(file_content);
            return ESP_FAIL;
        }

    } else {
        ESP_LOGE(TAG, "set_device_conf(): No master key found or invalid");
        cJSON_Delete(j_cfg_root);
        free(file_content);
        return ESP_ERR_NOT_SUPPORTED;
    }

    //Free memory ocupied by the JSON object (parser allocates /w malloc()) and file content on success
    if (j_cfg_root != NULL) {
        ESP_LOGD(TAG, "set_device_conf(): Freeing up memory occupied by JSON object");
        cJSON_Delete(j_cfg_root);
    }
    else {
        ESP_LOGW(TAG, "set_device_conf(): JSON object memory was free already");
    }

    //Clean up and call to read_cfg_file() allocated memory for the contents which need to be free'd up
    deinit_secure_storage();
    free(file_content);
    return ESP_OK;
}

/* Read configuration data from secure storage */
esp_err_t get_device_conf(void* stored_id, size_t id_len, void* stored_key, size_t key_len) {
    ESP_LOGD(TAG, "Calling get_device_conf()");
    if(init_secure_storage() != ESP_OK) {
        return ESP_FAIL;
    }

    esp_err_t err = get_secure_storage(J_ROOT_OBJ_KEY_STR, J_DEV_ID_KEY_STR, stored_id, &id_len, true); //device ID
    if (err != ESP_OK) {
        deinit_secure_storage();
        return err;
    }

    err = get_secure_storage(J_ROOT_OBJ_KEY_STR, J_MKEY_KEY_STR, stored_key, &key_len, false); //master key
    if (err != ESP_OK) {
        deinit_secure_storage();
        return err;
    }

    deinit_secure_storage();
    return ESP_OK;
}
