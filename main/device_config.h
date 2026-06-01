#ifndef _DEVICE_CONFIG_H
#define _DEVICE_CONFIG_H

#ifdef __cplusplus
extern "C" {
#endif

#define J_ROOT_OBJ_KEY_STR "device_config" //containing JSON object, also NVS namespace name
#define J_DEV_ID_KEY_STR "dev_id" //device ID key in JSON
#define J_MKEY_KEY_STR "master_key" //master key in JSON
#define MAX_DEV_ID_LENGTH 32 //device ID enght in bytes
#define MASTER_KEY_LENGTH 32 //master key length in bytes (256-bit AES)
#define MAX_CONF_FILE_LENGTH (MAX_DEV_ID_LENGTH + MASTER_KEY_LENGTH) * 5 //file length in bytes

esp_err_t set_device_conf(const char* filename);
esp_err_t get_device_conf(void* stored_id, size_t id_len, void* stored_key, size_t key_len);

#ifdef __cplusplus
}
#endif

#endif