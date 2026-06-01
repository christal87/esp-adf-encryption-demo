#ifndef _RANDOM_IV_GEN_H
#define _RANDOM_IV_GEN_H

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t generate_random_iv(char *iv, size_t len);

#ifdef __cplusplus
}
#endif

#endif