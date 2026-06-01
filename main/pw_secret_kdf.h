#ifndef _PW_SECRET_KDF_H
#define _PW_SECRET_KDF_H

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t derive_key(char *mkey_in, size_t mkey_len, char *key_out, size_t key_len, char *salt_out, size_t salt_len);

#ifdef __cplusplus
}
#endif

#endif