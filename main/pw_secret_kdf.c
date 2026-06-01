#include "esp_log.h" //log macro fn
#include "esp_err.h" //idf error type
#include "esp_timer.h" //debug log esp_timer

#include "random_iv_gen.h" //personalized random iv used as salt here
#include "mbedtls/hkdf.h" //HKDF key from master key, HKDF macro needs to be defined here or in sdkconfig

//#include <string.h> //memcpy, strlen

static const char *TAG = "PW_SECRET_KDF";

/* Print mbed TLS error code then fail */
static esp_err_t mbedtls_error_handler(int ret) {
    if (ret != 0) {
        ESP_LOGE(TAG, "Mbed TLS error code: -0x%04X", -ret);
        return ESP_FAIL;
    }
    return ESP_OK;
}

/* Derive key from input password then return it with the salt used as an input array modification */
esp_err_t derive_key(char *mkey_in, size_t mkey_len, char *key_out, size_t key_len, char *salt_out, size_t salt_len){ 
    ESP_LOGD(TAG, "Calling derive_key()");
    
    //Reuse random IV generator to generate a password salt
    char salt[16] = {0};
    if(generate_random_iv(salt, sizeof(salt) / sizeof(salt[0])) == ESP_FAIL ) {
        ESP_LOGE(TAG, "derive_key(): generating salt failed");
        return ESP_FAIL;
    }

    //Check internal vs external salt length
    if(salt_len != (sizeof(salt) / sizeof(salt[0]))) {
        ESP_LOGE(TAG, "derive_key(): Wrong salt length, destination should not be %d bytes long", salt_len);
        return ESP_FAIL;
    }
    //Then copy new salt into output array for further processing
    else {
        for (int i=0; i<salt_len; i++){
            salt_out[i] = salt[i];
        }
        ESP_LOGD(TAG, "derive_key(): Salt length is %d", sizeof(salt) / sizeof(salt[0]));
        ESP_LOGV(TAG, "derive_key(): Salt used is");
        ESP_LOG_BUFFER_HEX_LEVEL(TAG, salt_out, salt_len, ESP_LOG_VERBOSE);
    }

    //Key derivation using HKDF function
    char derived_key[32] = {0};
    //Check internal vs external key size
    if(key_len != (sizeof(derived_key) / sizeof(derived_key[0]))) {
        ESP_LOGE(TAG, "derive_key(): Wrong key length, destination should not be %d bytes long", key_len);
        return ESP_FAIL;
    }
    else {
        //HKDF HMAC SHA256 key derivation takes only 0.005492secs
        const mbedtls_md_info_t *md_info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
        ESP_LOGD(TAG, "Before derive_key(): %lld usec", esp_timer_get_time());
        int ret = mbedtls_hkdf(md_info, (unsigned char*)salt_out, salt_len, (unsigned char*)mkey_in, mkey_len, NULL, 0, (unsigned char*)derived_key, sizeof(derived_key) / sizeof(derived_key[0]));
        ESP_LOGD(TAG, "After derive_key():  %lld usec", esp_timer_get_time());
        if (mbedtls_error_handler(ret) == ESP_FAIL) {
            ESP_LOGE(TAG, "derive_key(): Mbed TLS error: Failed to derive key");
            return ESP_FAIL;
        }
        //Successful key derivation
        else {
            ESP_LOGV(TAG, "derived_key:");
            ESP_LOG_BUFFER_HEX_LEVEL(TAG, derived_key, key_len, ESP_LOG_VERBOSE);

            //Then copy derived key into output array for further processing
            for (int i=0; i<key_len; i++){
                key_out[i] = (char)derived_key[i];
            }
        }
    }

    return ESP_OK;
}
