#ifndef _SECURE_STORAGE_H
#define _SECURE_STORAGE_H

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t init_secure_storage();
esp_err_t set_secure_storage(const char* namespace, const char* key, const void* value, size_t length, bool is_string);
esp_err_t get_secure_storage(const char* namespace, const char* key, void* out_value, size_t* length, bool is_string);
esp_err_t deinit_secure_storage();

#ifdef __cplusplus
}
#endif

#endif