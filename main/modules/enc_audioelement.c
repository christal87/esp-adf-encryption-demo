
#include <string.h>
#include "enc_audioelement.h"
#include "audio_mem.h"
#include "esp_log.h"

//#include "mbedtls/aes.h"
#include "mbedtls/cipher.h"

#include "esp_timer.h"
 
static const char *TAG = "ENC_STREAM";

//Encryption context
mbedtls_cipher_context_t cipher_ctx;
const mbedtls_cipher_info_t *cipher_info;

//Encryption buffer
unsigned char encrypted[4096];

//Encryption config & status
typedef struct enc_stream {
    audio_stream_type_t type;
    char *key;
    int key_len;
    char *salt;
    int salt_len;
    char *iv;
    int iv_len;
    bool is_open;
} enc_stream_t;

/* Print mbed TLS error code then fail */
static esp_err_t mbedtls_error_handler(int ret) {
    if (ret != 0) {
        ESP_LOGE(TAG, "Mbed TLS error code: -0x%04X", -ret);
        return ESP_FAIL;
    }
    return ESP_OK;
}

/* Initialize and set up encryption paramenters */
static esp_err_t _enc_open(audio_element_handle_t self) {
    ESP_LOGD(TAG, "_enc_open(): called");
    AUDIO_MEM_SHOW(TAG);

    enc_stream_t *enc = (enc_stream_t *)audio_element_getdata(self);
    AUDIO_NULL_CHECK(TAG, enc, return ESP_FAIL);
    if (enc->is_open) {
        ESP_LOGW(TAG, "_enc_open(): already opened");
        return ESP_FAIL;
    }

    ESP_LOGV(TAG, "_enc_open(): Encryption key:");
    ESP_LOG_BUFFER_HEX_LEVEL(TAG, (char*)enc->key, enc->key_len, ESP_LOG_VERBOSE);
    
    ESP_LOGV(TAG, "_enc_open(): Encryption key's salt:");
    ESP_LOG_BUFFER_HEX_LEVEL(TAG, (char*)enc->salt, enc->salt_len, ESP_LOG_VERBOSE);

    ESP_LOGV(TAG, "_enc_open(): Starting IV:");
    ESP_LOG_BUFFER_HEX_LEVEL(TAG, (char*)enc->iv, enc->iv_len, ESP_LOG_VERBOSE);

    //TODO: validate key and IV existence, length, NULL, etc.

    //Init mbed TLS, setup the cipher context for AES-256-CFB128
    mbedtls_cipher_init(&cipher_ctx);
    cipher_info = mbedtls_cipher_info_from_type(MBEDTLS_CIPHER_AES_256_CFB128);
    if (cipher_info == NULL) {
        ESP_LOGE(TAG, "_enc_open(): Mbed TLS error: Cipher type info not found!");
        return ESP_FAIL;
    }

    //Setup the context with the cipher information
    int encret = 0;
    encret = mbedtls_cipher_setup(&cipher_ctx, cipher_info);
    if (mbedtls_error_handler(encret) == ESP_FAIL) {
        ESP_LOGE(TAG, "_enc_open(): Mbed TLS error: Failed to set up context using given cipher type info!");
        return ESP_FAIL;
    }

    //Set the encryption key
    encret = mbedtls_cipher_setkey(&cipher_ctx, (unsigned char*)enc->key, enc->key_len*8, MBEDTLS_ENCRYPT);
    if (mbedtls_error_handler(encret) == ESP_FAIL) {
        ESP_LOGE(TAG, "_enc_open(): Mbed TLS error: Failed to set up context using given encryption key!");
        return ESP_FAIL;
    }

    //Set the IV
    encret = mbedtls_cipher_set_iv(&cipher_ctx, (unsigned char*)enc->iv, enc->iv_len);
    if (mbedtls_error_handler(encret) == ESP_FAIL) {
        ESP_LOGE(TAG, "_enc_open(): Mbed TLS error: Failed to set up context using given encryption IV!");
        return ESP_FAIL;
    }

    //Reset cipher state as a cautionary measure
    encret = mbedtls_cipher_reset(&cipher_ctx);
    if (mbedtls_error_handler(encret) == ESP_FAIL) {
        ESP_LOGE(TAG, "_enc_open(): Mbed TLS error: Failed to reset the cipher context!");
        return ESP_FAIL;
    }

    audio_element_info_t info;
    /*char *uri = audio_element_get_uri(self);
    if (NULL == uri) {
        ESP_LOGE(TAG, "Error, uri is not set");
        return ESP_FAIL;
    }
    ESP_LOGD(TAG, "_enc_open, uri:%s", uri);*/

    audio_element_getinfo(self, &info);
    enc->is_open = true;

    //Embed key's salt into the beginning of the file before processing begins
    ESP_LOGD(TAG, "_enc_open(): Write salt to file, length: %d bytes", enc->salt_len);
    if (audio_element_output(self, (char*)enc->salt, enc->salt_len) <= 0) {
        ESP_LOGE(TAG, "_enc_open: Failed to append salt to file, is missing or other rb output error");
        return ESP_FAIL;
    }

    //Embed IV after the salt of the file before processing begins
    if (audio_element_output(self, (char*)enc->iv, enc->iv_len) <= 0) {
        ESP_LOGE(TAG, "_enc_open: Failed to append IV to file, is missing or other rb output error");
        return ESP_FAIL;
    }

    int ret = audio_element_set_total_bytes(self, info.total_bytes);

    return ret;
}

int _enc_process(audio_element_handle_t self, char *buf, int len) {
    size_t output_len = 0;

    //get enc config values
    enc_stream_t *enc = (enc_stream_t *)audio_element_getdata(self);
    AUDIO_NULL_CHECK(TAG, enc, return ESP_FAIL);

    //trigger read ringbuffer or read callback (depends on impementation)
    int rsize = audio_element_input(self, buf, len);

    ESP_LOGV(TAG, "----_enc_process(): called----");
    AUDIO_MEM_SHOW(TAG);

    ESP_LOGV(TAG, "_enc_process(): Input rsize: %d bytes", rsize);
    
    ESP_LOGV(TAG, "_enc_process(): Input len: %d bytes", len);

    ESP_LOGV(TAG, "_enc_process(): Buf in (16 byte window):");
    ESP_LOG_BUFFER_HEX_LEVEL(TAG, buf, 16, ESP_LOG_VERBOSE);

    //canary bytes used to change real buf values into a known data pattern (helps debugging encryption ctx & iv reset), TODO: remove
    /*for (int i = 0; i<rsize; i++){
        buf[i] = 0xA5;
    }*/

    ESP_LOGV(TAG, "_enc_process(): Clearhex (16 byte window):");
    ESP_LOG_BUFFER_HEX_LEVEL(TAG, buf, 16, ESP_LOG_VERBOSE);

    /* avoid output callback when negative audio_element_err_t return value is present as the input buffer size, 
     * such as AEL_IO_ABORT which causes the whole app_main() function to stop running (also never calling _enc_close()) */
    int wsize = 0;
    if (rsize > 0) {
        // Reset encrypted output buffer, Output buffers must be large enough
        memset(encrypted, 0, sizeof(encrypted));

        // Perform the encryption on one or more buffers with same key
        ESP_LOGV(TAG, "_enc_process(): Before enc: %lld usec", esp_timer_get_time());
        int encret = mbedtls_cipher_update(&cipher_ctx, (unsigned char*)buf, (size_t)len, encrypted, &output_len);
        ESP_LOGV(TAG, "_enc_process(): After enc: %lld usec", esp_timer_get_time());
        if (mbedtls_error_handler(encret) == ESP_FAIL) {
            ESP_LOGE(TAG, "_enc_process(): Mbed TLS error: Failed while running encryption!");
            return ESP_FAIL;
        }
        ESP_LOGV(TAG, "_enc_process(): Ciphertext (16 byte window):");
        ESP_LOG_BUFFER_HEX_LEVEL(TAG, encrypted, 16, ESP_LOG_VERBOSE);

        // Overwrite buffer with casted ciphertext
        for (int i = 0; i<rsize; i++){
            buf[i] = (char)encrypted[i];
        }

        //trigger write ringbuffer or write callback (depends on impementation)
        wsize = audio_element_output(self, buf, rsize);
    }
    else {
        //flush and discard remaining data
        int tmp = mbedtls_cipher_finish(&cipher_ctx, encrypted, &output_len);
        ESP_LOGV(TAG, "_enc_process(): mbedtls_cipher_finish() return code: %d", tmp);

        ESP_LOGV(TAG, "_enc_process(): Ciphertext (16 byte window) after finish:");
        ESP_LOG_BUFFER_HEX_LEVEL(TAG, encrypted, 16, ESP_LOG_VERBOSE);

        wsize = rsize;
    }
    
    ESP_LOGV(TAG, "_enc_process(): Buf out (16 byte window):");
    ESP_LOG_BUFFER_HEX_LEVEL(TAG, buf, 16, ESP_LOG_VERBOSE);

    ESP_LOGV(TAG, "_enc_process(): Output wsize: %d bytes", wsize);

    ESP_LOGV(TAG, "----_enc_process() ending----");

    return wsize;
}

/* gracefully close encoder */
static esp_err_t _enc_close(audio_element_handle_t self) {
    ESP_LOGD(TAG, "_enc_close(): called");

    enc_stream_t *enc = (enc_stream_t *)audio_element_getdata(self);

    audio_element_info_t info;
    audio_element_getinfo(self, &info);

    if (enc->is_open) {
        enc->is_open = false;
    }
    else {
        ESP_LOGW(TAG, "_enc_close(): nothing to close");
        return ESP_FAIL;
    }

    //report back events and reset element info byte position when not in paused state
    if (AEL_STATE_PAUSED != audio_element_get_state(self)) {
    audio_element_report_info(self);
    audio_element_set_byte_pos(self, 0);
    }

    AUDIO_MEM_SHOW(TAG);
    return ESP_OK;
}

/* destroy encoder, TODO: free up memory from resources (structs, etc.) */
static esp_err_t _enc_destroy(audio_element_handle_t self) {
    ESP_LOGD(TAG, "_enc_destroy(): called");

    esp_err_t ret = ESP_OK;
    // Reset cipher state as a cautionary measure
    int encret = mbedtls_cipher_reset(&cipher_ctx);
    if (mbedtls_error_handler(encret) == ESP_FAIL) {
        ESP_LOGE(TAG, "_enc_destroy(): Mbed TLS error: Failed to reset the cipher context!");
        ret = ESP_FAIL;
    }
    //Deinit mbed TLS
    mbedtls_cipher_free(&cipher_ctx);

    enc_stream_t *enc = (enc_stream_t *)audio_element_getdata(self);
    audio_free(enc);

    AUDIO_MEM_SHOW(TAG);
    return ret;
}

/* Define encoder callbacks and proxy configuration values of the task config and enc setup */
audio_element_handle_t enc_stream_init(enc_stream_cfg_t *config)
{
    ESP_LOGD(TAG, "_enc_stream_init(): called");
    audio_element_handle_t el;
    enc_stream_t *enc = audio_calloc(1, sizeof(enc_stream_t));
    AUDIO_MEM_CHECK(TAG, enc, return NULL);

    audio_element_cfg_t cfg = DEFAULT_AUDIO_ELEMENT_CONFIG();
    cfg.open = _enc_open;
    cfg.close = _enc_close;
    cfg.process = _enc_process;
    cfg.destroy = _enc_destroy;
    cfg.task_stack = config->task_stack;
    cfg.task_prio = config->task_prio;
    cfg.task_core = config->task_core;
    cfg.out_rb_size = config->out_rb_size;
    cfg.buffer_len = config->buf_sz;
    cfg.stack_in_ext = config->ext_stack;
    if (cfg.buffer_len == 0) {
        cfg.buffer_len = ENC_STREAM_BUF_SIZE;
    }
    cfg.tag = "enc_steam";

    enc->type = config->type;
    enc->key = config->key;
    enc->key_len = config->key_len;
    enc->salt = config->salt;
    enc->salt_len = config->salt_len;
    enc->iv = config->iv;
    enc->iv_len = config->iv_len;

    el = audio_element_init(&cfg);

    AUDIO_MEM_CHECK(TAG, el, goto _enc_init_exit);
    audio_element_setdata(el, enc);
    AUDIO_MEM_SHOW(TAG);
    return el;

_enc_init_exit:
    ESP_LOGD(TAG, "_enc_init_exit(): called");
    audio_free(enc);
    AUDIO_MEM_SHOW(TAG);
    return NULL;
}
