#include "esp_mac.h" //MAC address
#include "bootloader_random.h" //bootloader code has hw random
//#include "esp_random.h" //built-in random function
#include "mbedtls/ctr_drbg.h" //mbedtls CTR-DRBG
#include "entropy_poll.h" //hw poll fn

#include "esp_err.h" //idf error type
#include "esp_log.h" //log macro fn

//#include <string.h> //memcpy, strlen

static const char *TAG = "RANDOM_IV_GEN";

/* Print mbed TLS error code then fail */
static esp_err_t mbedtls_error_handler(int ret) {
    if (ret != 0) {
        ESP_LOGE(TAG, "Mbed TLS error code: -0x%04X", -ret);
        return ESP_FAIL;
    }
    return ESP_OK;
}

/* Seed personalization using factory programmed MAC address */
static esp_err_t get_seed_pers(char *mac, size_t len){
    ESP_LOGD(TAG, "Calling get_seed_pers()");
    //get factory programmed EUI-48 (6 byte) base mac addr (eFuse BLK0)
    char base_mac_addr[6] = {0};
    if(len != (sizeof(base_mac_addr) / sizeof(base_mac_addr[0]))){
        ESP_LOGE(TAG, "get_seed_pers(): Wrong MAC length, destination should not be %d bytes long", len);
        return ESP_FAIL;
    }
    if(esp_read_mac((unsigned char*)base_mac_addr, ESP_MAC_EFUSE_FACTORY) != 0) {
        ESP_LOGE(TAG, "get_seed_pers(): Failed to get device EUI-48");
        return ESP_FAIL;
    }
    ESP_LOGD(TAG, "Base_mac_addr is %d bytes", sizeof(base_mac_addr));
    ESP_LOGV(TAG, "get_seed_pers(): EUI-48 at eFuse BLK0:");
    ESP_LOG_BUFFER_HEX_LEVEL(TAG, base_mac_addr, 6, ESP_LOG_VERBOSE);
    for(int i = 0; i < len; i++){
        mac[i] = base_mac_addr[i];
    }
    return ESP_OK;
}

/* Init and seed mbedTLS CTR-DRBG using entropy captured from hw RNG */
esp_err_t generate_random_iv(char *iv, size_t len){
    ESP_LOGD(TAG, "Calling generate_random_iv()");
    char eui48_personalization[6] = {0}; //temporary local seed personalization storage
    char tmp_iv[16] = {0}; //temporary local IV storage
    mbedtls_entropy_context entropy; //local entropy source context
    mbedtls_ctr_drbg_context ctr_drbg; //local DRBG context

    int ret = get_seed_pers(eui48_personalization, sizeof(eui48_personalization) / sizeof(eui48_personalization[0]));
    if(ret != 0)
    {
        ESP_LOGE(TAG, "generate_random_iv(): Getting seed personalization failed");
        return ESP_FAIL;
    }
    ESP_LOGV(TAG, "generate_random_iv(): Got %d bytes of seed personalization", sizeof(eui48_personalization));
    ESP_LOG_BUFFER_HEX_LEVEL(TAG, eui48_personalization, 6, ESP_LOG_VERBOSE);

    /* Set up an entropy and DRBG context (these functions return void) */
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&ctr_drbg);

    /* Enables use of low-speed SAR ADC (500kHz) as an entropy source
     * (or wifi radio HS ADC if available), otherwise RNG is pseudo-random only */
    bootloader_random_enable();

    /* Add the hw entropy poll source /w higher threshold which calls esp_fill_random() through an 
     * MBEDTLS_ENTROPY_HARDWARE_ALT macro-defined mbedtls_hardware_poll() function implemented in the background */
    ret = mbedtls_entropy_add_source(&entropy, mbedtls_hardware_poll, NULL, 256, MBEDTLS_ENTROPY_SOURCE_STRONG);
    if (mbedtls_error_handler(ret) == ESP_FAIL) {
        ESP_LOGE(TAG, "generate_random_iv(): Mbed TLS error: Failed to add an entropy source");
        return ESP_FAIL;
    }
    
    /* Seed using our customized entropy source plus the added personalization /w a "unique" MAC addr */
    ret = mbedtls_ctr_drbg_seed(&ctr_drbg, mbedtls_entropy_func, &entropy, (const unsigned char *)eui48_personalization, sizeof(eui48_personalization) / sizeof(eui48_personalization[0]));
    if (mbedtls_error_handler(ret) == ESP_FAIL) {
        ESP_LOGE(TAG, "generate_random_iv(): Mbed TLS error: Entropy source failed");
        return ESP_FAIL;
    }

    /* Use previous customized steps to fill a temporary array with random bytes which is passed as an input array modification */
    ret = mbedtls_ctr_drbg_random(&ctr_drbg, (unsigned char*)tmp_iv, sizeof(tmp_iv));
    if (mbedtls_error_handler(ret) == ESP_FAIL) {
        ESP_LOGE(TAG, "generate_random_iv(): Mbed TLS error: Entropy source failed or request too big");
        return ESP_FAIL;
    }
    else if(len != (sizeof(tmp_iv) / sizeof(tmp_iv[0]))){
        ESP_LOGE(TAG, "generate_random_iv(): Wrong IV length, destination should not be %d bytes long", len);
        return ESP_FAIL;
    }
    else {
        ESP_LOGD(TAG, "generate_random_iv(): %d byte IV generated", sizeof(tmp_iv) / sizeof(tmp_iv[0]));
        ESP_LOG_BUFFER_HEX_LEVEL(TAG, tmp_iv, sizeof(tmp_iv) / sizeof(tmp_iv[0]), ESP_LOG_VERBOSE);
        for (int i=0; i<len; i++){
            iv[i] = tmp_iv[i];
        }
    }
    
    /* Free up used contexts (these functions return void) */
    mbedtls_ctr_drbg_free(&ctr_drbg);
    mbedtls_entropy_free(&entropy);

    /* Finally re-disable entropy source to avoid a conflict with the ADC (and I2S) peripheral */
    bootloader_random_disable();

    return ESP_OK;
};
