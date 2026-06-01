/* Record amr/opus/aac/adpcm/wav into an encrypted file on the SD Card */

//TODO: implement recording loop, file and directory management by taking FAT32 limitations into account ( in fs_management.c get_next_path() )

#include "esp_log.h"
#include "audio_element.h"
#include "audio_common.h"
#include "audio_hal.h"
#include "fatfs_stream.h"
#include "i2s_stream.h"
#include "esp_peripherals.h"
#include "periph_sdcard.h"
#ifdef CONFIG_CHOICE_AMR_WB
    #include "amrwb_encoder.h"
#elif defined CONFIG_CHOICE_AMR_NB
    #include "amrnb_encoder.h"
#elif defined CONFIG_CHOICE_OPUS_DEFAULT
    #include "opus_encoder.h" //sample rate at 48k according to VLC, but according to the default config it should be 16k (also wrong in ffprobe, bitrate is a little higher)
#elif defined CONFIG_CHOICE_AAC_DEFAULT
    #include "aac_encoder.h" //stereo even when configured as mono, also bit and sample rate looks double as configured according to VLC (OK with file and ffprobe command)
#elif defined CONFIG_CHOICE_ADPCM_DEFAULT
    #include "adpcm_encoder.h" //can be set to use or omit IMA-ADPCM headers
#elif defined CONFIG_CHOICE_WAV_DEFAULT
    #include "wav_encoder.h" //need a different implementation when writing salt&iv because writing the wav header takes precedence and that's not even encrypted
#endif

#include "board.h"

#include "esp_timer.h"
#include "audio_mem.h"
#include "esp_task_wdt.h" //esp_task_wdt_deinit()

#include "debug.h" //print_real_time_stats()
#include "random_iv_gen.h"
#include "pw_secret_kdf.h"
#include "enc_audioelement.h"
#include "device_config.h"
#include "secure_storage.h"
#include "fs_management.h" //get_disk_space(), get_file_size(), get_next_path()

//#include <string.h>

static const char *TAG = "REC_AMR_SDCARD";
//#define RECORD_TIME_SECONDS (10)
//#define RECORD_TIME_SECONDS (3600) //1hour
//#define RECORD_TIME_SECONDS (223200) //62hours
#define RECORD_TIME_SECONDS (540000) //6.25days, more than 4GB
//#define RING_BUFFER_SIZE    (8 * 1024) //default rb sizes
#define RING_BUFFER_SIZE    (16 * 1024) //higher rb sizes to optimize tasks on higher sampling rates

/* Disable global WDT, suspend all tasks and enter infinite loop on an unrecoverable error */
void halt_on_error(bool reconfig, int err_code) {
    ESP_LOGD(TAG, "Calling halt_on_error() with code: %d", err_code);
    //blink an error code only if it occured in a device (re)configuration state
    if (reconfig == true) {
        ESP_LOGD(TAG, "halt_on_error(): Blinking error code on LED...");
        //TODO: blink error code
    }
    else {
        ESP_LOGD(TAG, "halt_on_error(): Silently logging error code to file...");
        //TODO: write error code to file
    }
    ESP_LOGD(TAG, "halt_on_error(): Unrecoverable error, shutting down");
    esp_task_wdt_deinit(); //Disable global WDT.
    vTaskSuspendAll(); //Suspend all other RTOS tasks.
    while (1) {} //Loop forever.
}

esp_err_t audio_element_event_handler(audio_element_handle_t self, audio_event_iface_msg_t *event, void *ctx)
{
    ESP_LOGI(TAG, "Audio event %d from %s element", event->cmd, audio_element_get_tag(self));
    if (event->cmd == AEL_MSG_CMD_REPORT_STATUS) {
        switch ((int) event->data) {
            case AEL_STATUS_STATE_RUNNING:
                ESP_LOGI(TAG, "AEL_STATUS_STATE_RUNNING");
                break;
            case AEL_STATUS_STATE_STOPPED:
                ESP_LOGI(TAG, "AEL_STATUS_STATE_STOPPED");
                break;
            case AEL_STATUS_STATE_FINISHED:
                ESP_LOGI(TAG, "AEL_STATUS_STATE_FINISHED");
                break;
            default:
                ESP_LOGI(TAG, "Some other event = %d", (int) event->data);
        }
    }
    return ESP_OK;
}

void app_main(void)
{
    /*
     * Lower level audio element ringbuffer pipelines:
     * i2s_stream_reader -> ringbuf1 -> amr_encoder -> ringbuf2 -> fatfs_stream_writer
     * i2s_stream_reader -> ringbuf1 -> opus_encoder -> ringbuf2 -> fatfs_stream_writer
     * i2s_stream_reader -> ringbuf1 -> aac_encoder -> ringbuf2 -> fatfs_stream_writer
     * i2s_stream_reader -> ringbuf1 -> adpcm_encoder -> ringbuf2 -> fatfs_stream_writer
     * i2s_stream_reader -> ringbuf1 -> wav_encoder -> ringbuf2 -> fatfs_stream_writer
     * i2s_stream_reader -> ringbuf1 -> adpcm_encoder -> ringbuf3 -> cfb_encoder -> ringbuf2 -> fatfs_stream_writer
     * i2s_stream_reader -> ringbuf1 -> opus_encoder -> ringbuf3 -> cfb_encoder -> ringbuf2 -> fatfs_stream_writer
     */

#ifdef CONFIG_CHOICE_AMR_WB
    audio_element_handle_t amr_encoder;
#elif defined CONFIG_CHOICE_AMR_NB
    audio_element_handle_t amr_encoder;
#elif defined CONFIG_CHOICE_OPUS_DEFAULT
    audio_element_handle_t opus_encoder;
#elif defined CONFIG_CHOICE_AAC_DEFAULT
    audio_element_handle_t aac_encoder;
#elif defined CONFIG_CHOICE_ADPCM_DEFAULT
    audio_element_handle_t adpcm_encoder;
#elif defined CONFIG_CHOICE_WAV_DEFAULT
    audio_element_handle_t wav_encoder;
#endif

    //audio_element_handle_t i2s_stream_reader, fatfs_stream_writer; //plain
    audio_element_handle_t i2s_stream_reader, fatfs_stream_writer, enc_audioelement; //encrypted
    //ringbuf_handle_t ringbuf1, ringbuf2; //plain
    ringbuf_handle_t ringbuf1, ringbuf3, ringbuf2; //encrypted

    int sample_rate = 0;

    esp_log_level_set("*", ESP_LOG_WARN);
    //esp_log_level_set(TAG, ESP_LOG_INFO);
    esp_log_level_set(TAG, ESP_LOG_DEBUG);

    //esp_log_level_set("ENC_STREAM", ESP_LOG_VERBOSE); //encryption module log level verbose
    //esp_log_level_set("ENC_STREAM", ESP_LOG_DEBUG);
    //esp_log_level_set("ENC_STREAM", ESP_LOG_INFO);
    esp_log_level_set("ENC_STREAM", ESP_LOG_WARN);

    //esp_log_level_set("RANDOM_IV_GEN", ESP_LOG_VERBOSE); //random module log level verbose
    esp_log_level_set("RANDOM_IV_GEN", ESP_LOG_INFO);

    //esp_log_level_set("PW_SECRET_KDF", ESP_LOG_VERBOSE); //KDF module log level verbose
    //esp_log_level_set("PW_SECRET_KDF", ESP_LOG_DEBUG);
    esp_log_level_set("PW_SECRET_KDF", ESP_LOG_INFO);

    //esp_log_level_set("DEVICE_CONFIG", ESP_LOG_VERBOSE); //configuration module log level verbose
    //esp_log_level_set("DEVICE_CONFIG", ESP_LOG_DEBUG);
    esp_log_level_set("DEVICE_CONFIG", ESP_LOG_INFO);

    //esp_log_level_set("SECURE_STORAGE", ESP_LOG_VERBOSE); //secure storage module log level verbose
    //esp_log_level_set("SECURE_STORAGE", ESP_LOG_DEBUG);
    esp_log_level_set("SECURE_STORAGE", ESP_LOG_INFO);

    esp_log_level_set("FS_MANAGEMENT", ESP_LOG_VERBOSE); //filesystem mgmt module log level verbose
    //esp_log_level_set("FS_MANAGEMENT", ESP_LOG_DEBUG);
    //esp_log_level_set("FS_MANAGEMENT", ESP_LOG_INFO);

    //esp_log_level_set("ESP32_WROVER_KIT_BOARD", ESP_LOG_VERBOSE); //board module log level verbose
    //esp_log_level_set("PERIPH_SDCARD", ESP_LOG_VERBOSE); //adf sdcard peripheral module log level
    //esp_log_level_set("SDCARD", ESP_LOG_VERBOSE); //adf lower level sdcard module log level

    //esp_log_level_set("OPUS_ENCODER", ESP_LOG_VERBOSE); //opus encoder module log level verbose
    //esp_log_level_set("I2S_STREAM_IDF5.x", ESP_LOG_VERBOSE); //i2s stream module idfv5 log level verbose
    //esp_log_level_set("I2S_STREAM", ESP_LOG_VERBOSE); //i2s stream module idfv5 log level verbose

    /* -------------------------startup----------------------- */

    AUDIO_MEM_SHOW(TAG);

    ESP_LOGI(TAG, "[1.0] Mount sdcard");

    vTaskDelay(2000 / portTICK_RATE_MS); //delay to avoid missing out on upcoming function call's output

    //Initialize peripherals management
    esp_periph_config_t periph_cfg = DEFAULT_ESP_PERIPH_SET_CONFIG();
    esp_periph_set_handle_t set = esp_periph_set_init(&periph_cfg);

    //Initialize SD Card peripheral, TODO: block until card inserted and ready
    //TODO: investigate SDMMC_FREQ_HIGHSPEED usage: sdcard.c, sdmmc_host_set_card_clk(), sdmmc_host_t, SDMMC_HOST_DEFAULT()
    if (audio_board_sdcard_init(set, SD_MODE_4_LINE) != ESP_OK) {
        halt_on_error(false, 1);
    } 

    /* --------------testing-------------- */

    get_disk_space("/sdcard");

    //point of no return for testing purposes
    /*while (1) {
        vTaskDelay(1000 / portTICK_RATE_MS);
    }*/

    /* --------------testing-------------- */

    //Keys, salt, IV and ID and their lengths
    //TODO: put master_key & dev_id into a device_conf struct
    char master_key[32] = {0};
    size_t master_key_len = sizeof(master_key) / sizeof(master_key[0]);

    char dev_id[32] = {0};
    size_t dev_id_len = sizeof(dev_id) / sizeof(dev_id[0]);

    //TODO: put gen_key, gen_salt & gen_iv into a file_rec_session struct
    char gen_key[32] = {0};
    size_t gen_key_len = sizeof(gen_key) / sizeof(gen_key[0]);

    char gen_salt[16] = {0};
    size_t gen_salt_len = sizeof(gen_salt) / sizeof(gen_salt[0]);

    char gen_iv[16] = {0};
    size_t gen_iv_len = sizeof(gen_iv) / sizeof(gen_iv[0]);


    //Try to get new configuration from SD card, try to parse correct JSON data if it exists, save valid config in the secure storage
    ESP_LOGI(TAG, "[1.1] Check for new configuration file on startup");
    esp_err_t err = set_device_conf("/sdcard/config.json");
    if(err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set new configuration from file on startup: %s", esp_err_to_name(err));
        //handle existing config file validity differently
        if(err != ESP_ERR_NOT_FOUND) {
            halt_on_error(true, err);
        }
    }
    
    //Try to grab saved config from the secure storage if it already exists, fail if it doesn't
    ESP_LOGI(TAG, "[1.2] Load saved configuration on startup");
    err = get_device_conf(dev_id, dev_id_len, master_key, master_key_len);
    if(err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to retrieve dev_id and master key on startup: %s", esp_err_to_name(err));
        halt_on_error(true, err);
    }
    ESP_LOGD(TAG, "dev_id on startup is: %s", dev_id);
    ESP_LOGD(TAG, "master_key on startup is:");
    ESP_LOG_BUFFER_HEX_LEVEL(TAG, master_key, master_key_len, ESP_LOG_DEBUG);

    //Try to derive key from stored master_key and extract used salt (/w real entropy before I2S peripheral is in use)
    ESP_LOGI(TAG, "[1.3] Derive encryption key on startup");
    err = derive_key(master_key, master_key_len, gen_key, gen_key_len, gen_salt, gen_salt_len);
    if(err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to derive encryption key on startup: %s", esp_err_to_name(err));
        halt_on_error(true, err);
    }
    ESP_LOGD(TAG, "gen_key on startup is:");
    ESP_LOG_BUFFER_HEX_LEVEL(TAG, gen_key, gen_key_len, ESP_LOG_DEBUG);
    ESP_LOGD(TAG, "gen_salt on startup is:");
    ESP_LOG_BUFFER_HEX_LEVEL(TAG, gen_salt, gen_salt_len, ESP_LOG_DEBUG);

    //Generate IV /w real entropy before I2S peripheral is in use
    ESP_LOGI(TAG, "[1.4] Generate random IV on startup");
    err = generate_random_iv(gen_iv, gen_iv_len);
    if(err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to generate random IV on startup: %s", esp_err_to_name(err));
        halt_on_error(true, err);
    }
    ESP_LOGD(TAG, "gen_iv on startup is:");
    ESP_LOG_BUFFER_HEX_LEVEL(TAG, gen_iv, gen_iv_len, ESP_LOG_DEBUG);

    //ESP_ERROR_CHECK(err); //abort() and reset when first IV generation failed as an unrecoverable error

    //Point of no return for testing purposes
    /*while (1) {
        vTaskDelay(1000 / portTICK_RATE_MS);
    }*/

    /* -------------------------startup----------------------- */
    ESP_LOGI(TAG, "[2.0] Create fatfs stream to write data to sdcard");
    fatfs_stream_cfg_t fatfs_cfg = FATFS_STREAM_CFG_DEFAULT();
    fatfs_cfg.type = AUDIO_STREAM_WRITER;
    //fatfs_cfg.task_prio = (10); //override fatfs stream writer task prio
    fatfs_cfg.task_prio = (9); //override fatfs stream writer task prio (/w encryption)
    fatfs_cfg.out_rb_size = RING_BUFFER_SIZE; //match global rb size
    fatfs_stream_writer = fatfs_stream_init(&fatfs_cfg);

    //Config encryption audio element
    ESP_LOGI(TAG, "[2.0.1] Init CFB encryption audio element");
    enc_stream_cfg_t enc_cfg = ENC_STREAM_CFG_DEFAULT();
    //enc_cfg.key = "ThisIsA16ByteKeyThisIsA16ByteK"; //shorter key, gets padded with zero bytes
    //enc_cfg.key = "ThisIsA16ByteKeyThisIsA16ByteKey1"; //longer key, gets stripped
    enc_cfg.key = gen_key; //encrypt using derived key
    enc_cfg.salt = gen_salt; //store derived key's salt
    //enc_cfg.iv = "ThisIsAnInitVe"; //shorter iv, MBEDTLS_ERR_CIPHER_BAD_INPUT_DATA (-0x6100)
    //enc_cfg.iv = "ThisIsAnInitVect1"; //longer iv, MBEDTLS_ERR_CIPHER_FEATURE_UNAVAILABLE (-0x6080)
    enc_cfg.iv = gen_iv; //encrypt using generated IV
    enc_cfg.key_len = gen_key_len;
    enc_cfg.salt_len = gen_salt_len;
    enc_cfg.iv_len = gen_iv_len;

    enc_audioelement = enc_stream_init(&enc_cfg); //encrypted

    ESP_LOGI(TAG, "[2.1] Create i2s stream to read audio data from codec chip");
    i2s_stream_cfg_t i2s_cfg = I2S_STREAM_CFG_DEFAULT();

#ifdef CONFIG_CHOICE_AMR_WB
    sample_rate = 16000;
#elif defined CONFIG_CHOICE_AMR_NB
    sample_rate = 8000;
#elif defined CONFIG_CHOICE_OPUS_DEFAULT
    sample_rate = 48000; //opus uses 48kHz units internally, range encoder is unstable(slow fp?), fails frequently at quant_band(), ec_enc_bits(), ec_write_byte_at_end() 
#elif defined CONFIG_CHOICE_AAC_DEFAULT
    sample_rate = 44100;
#elif defined CONFIG_CHOICE_ADPCM_DEFAULT
    sample_rate = 44100;
#elif defined CONFIG_CHOICE_WAV_DEFAULT
    sample_rate = 44100;
#endif

#if (ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 0))
    i2s_cfg.chan_cfg.id = CODEC_ADC_I2S_PORT;
    i2s_cfg.std_cfg.slot_cfg.slot_mode = I2S_SLOT_MODE_MONO;
    i2s_cfg.std_cfg.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;
    i2s_cfg.std_cfg.clk_cfg.sample_rate_hz = sample_rate;
#else
    i2s_cfg.i2s_port = CODEC_ADC_I2S_PORT;
    i2s_cfg.i2s_config.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;
    i2s_cfg.i2s_config.sample_rate = sample_rate;
#endif //(ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 0))

    i2s_cfg.type = AUDIO_STREAM_READER;
    i2s_cfg.use_alc = true; //enable I2S ALC
    i2s_cfg.task_prio = (12); //override i2s stream reader task prio to a lower value
    i2s_cfg.out_rb_size = RING_BUFFER_SIZE; //match global rb size

    i2s_stream_reader = i2s_stream_init(&i2s_cfg);

    //Set volume using I2S ALC
    //i2s_alc_volume_set(i2s_stream_reader, INT_MAX);
    //i2s_alc_volume_set(i2s_stream_reader, 1000);
    //i2s_alc_volume_set(i2s_stream_reader, 500);
    //i2s_alc_volume_set(i2s_stream_reader, 250);
    //i2s_alc_volume_set(i2s_stream_reader, 100);
    //i2s_alc_volume_set(i2s_stream_reader, 75);
    //i2s_alc_volume_set(i2s_stream_reader, 64); //changes in background noise not really noticeable above this value, a forum member stated something similar
    i2s_alc_volume_set(i2s_stream_reader, 60); //best to leave it somwhere a bit less than 64
    //i2s_alc_volume_set(i2s_stream_reader, 56); //still somewhat silent
    //i2s_alc_volume_set(i2s_stream_reader, 48); //somewhat more silent
    //i2s_alc_volume_set(i2s_stream_reader, 32); //starting to loose sensitivity

    ESP_LOGI(TAG, "[2.2] Create encoder to encode specified format");
#ifdef CONFIG_CHOICE_AMR_WB
    amrwb_encoder_cfg_t amr_enc_cfg = DEFAULT_AMRWB_ENCODER_CONFIG();
    amr_encoder = amrwb_encoder_init(&amr_enc_cfg);

#elif defined CONFIG_CHOICE_AMR_NB
    amrnb_encoder_cfg_t amr_enc_cfg = DEFAULT_AMRNB_ENCODER_CONFIG();
    amr_encoder = amrnb_encoder_init(&amr_enc_cfg);

#elif defined CONFIG_CHOICE_OPUS_DEFAULT
    opus_encoder_cfg_t opus_enc_cfg = DEFAULT_OPUS_ENCODER_CONFIG();
    opus_enc_cfg.sample_rate = sample_rate; //override 16k sample rate
    opus_enc_cfg.complexity = (1); //override complexity 10 -> 1
    opus_enc_cfg.out_rb_size = RING_BUFFER_SIZE; //override to raise default 2k and match global rb size
    //opus_enc_cfg.task_stack = (80 * 1024); //overriding to 80k made the encoder task running 100% stable, look for a lower sweet spot
    //opus_enc_cfg.task_stack = (50 * 1024); //fit for stack HWM of (48336 * 4B) with a 50% safety margin, but unstable, TODO: test > 50, < 80k
    opus_enc_cfg.task_stack = (60 * 1024); //overriding to 60k kept the encoder task still stable (tested for 21 hours)
    opus_enc_cfg.task_prio = (11); //override to get higher priority and lower CPU time 3 -> 11
    opus_encoder = encoder_opus_init(&opus_enc_cfg);
    opus_encoder_set_music_info(opus_encoder, sample_rate, 1, 16); //opus_encoder_cfg_t might not get passed the 16bit sample resolution

#elif defined CONFIG_CHOICE_AAC_DEFAULT
    aac_encoder_cfg_t aac_enc_cfg = DEFAULT_AAC_ENCODER_CONFIG();
    aac_enc_cfg.sample_rate = sample_rate;
    aac_enc_cfg.channel = (1);
    aac_encoder = aac_encoder_init(&aac_enc_cfg);

#elif defined CONFIG_CHOICE_ADPCM_DEFAULT
    adpcm_encoder_cfg_t adpcm_enc_cfg = DEFAULT_ADPCM_ENCODER_CONFIG();
    adpcm_enc_cfg.sample_rate = sample_rate;
    adpcm_enc_cfg.channel = (1);
    adpcm_encoder = adpcm_encoder_init(&adpcm_enc_cfg);

#elif defined CONFIG_CHOICE_WAV_DEFAULT
    wav_encoder_cfg_t wav_enc_cfg = DEFAULT_WAV_ENCODER_CONFIG();
    wav_encoder = wav_encoder_init(&wav_enc_cfg);

#endif

    ESP_LOGI(TAG, "[2.3] Create a ringbuffer and insert it between i2s reader and selected encoder");
    ringbuf1 = rb_create(RING_BUFFER_SIZE, 1); //plain
    audio_element_set_output_ringbuf(i2s_stream_reader, ringbuf1); //plain

#ifdef CONFIG_CHOICE_AMR_WB
    audio_element_set_input_ringbuf(amr_encoder, ringbuf1);
#elif defined CONFIG_CHOICE_AMR_NB
    audio_element_set_input_ringbuf(amr_encoder, ringbuf1);
#elif defined CONFIG_CHOICE_OPUS_DEFAULT
    audio_element_set_input_ringbuf(opus_encoder, ringbuf1);
#elif defined CONFIG_CHOICE_AAC_DEFAULT
    audio_element_set_input_ringbuf(aac_encoder, ringbuf1);
#elif defined CONFIG_CHOICE_ADPCM_DEFAULT
    audio_element_set_input_ringbuf(adpcm_encoder, ringbuf1);
#elif defined CONFIG_CHOICE_WAV_DEFAULT
    audio_element_set_input_ringbuf(wav_encoder, ringbuf1);
#endif

    //Create ringbuf3 data source to be encrypted
    ringbuf3 = rb_create(RING_BUFFER_SIZE, 1); //encrypted

    ESP_LOGI(TAG, "[2.4] Create a ringbuffer and insert it between selected encoder and fatfs_stream_writer");
    //ringbuf2 = rb_create(RING_BUFFER_SIZE, 1); //plain
    ringbuf2 = rb_create(32 * 1024, 1); //try a bigger buffer than globally set to compensate for slower sdcard writes
#ifdef CONFIG_CHOICE_AMR_WB
    //audio_element_set_output_ringbuf(amr_encoder, ringbuf2); //plain
    audio_element_set_output_ringbuf(amr_encoder, ringbuf3); //encrypted
#elif defined CONFIG_CHOICE_AMR_NB
    //audio_element_set_output_ringbuf(amr_encoder, ringbuf2); //plain
    audio_element_set_output_ringbuf(amr_encoder, ringbuf3); //encrypted
#elif defined CONFIG_CHOICE_OPUS_DEFAULT
    //audio_element_set_output_ringbuf(opus_encoder, ringbuf2); //plain
    audio_element_set_output_ringbuf(opus_encoder, ringbuf3); //encrypted
#elif defined CONFIG_CHOICE_AAC_DEFAULT
    //audio_element_set_output_ringbuf(aac_encoder, ringbuf2); //plain
    audio_element_set_output_ringbuf(aac_encoder, ringbuf3); //encrypted
#elif defined CONFIG_CHOICE_ADPCM_DEFAULT
    //audio_element_set_output_ringbuf(adpcm_encoder, ringbuf2); //plain
    audio_element_set_output_ringbuf(adpcm_encoder, ringbuf3); //encrypted

#elif defined CONFIG_CHOICE_WAV_DEFAULT
    //audio_element_set_output_ringbuf(wav_encoder, ringbuf2); //plain
    audio_element_set_output_ringbuf(wav_encoder, ringbuf3); //encrypted
#endif

    /* Chain-in encryption audio element as an extra step in the pipeline */
    //Encrypt encoded audio data coming from ringbuf3
    audio_element_set_input_ringbuf(enc_audioelement, ringbuf3); //encrypted
    //Pass cyphertext data into ringbuf2
    audio_element_set_output_ringbuf(enc_audioelement, ringbuf2); //enctypted

    audio_element_set_input_ringbuf(fatfs_stream_writer, ringbuf2); //plain

    ESP_LOGI(TAG, "[2.5] Set up  uri (file as fatfs_stream, extension as selected encoder)");
#ifdef CONFIG_CHOICE_AMR_WB
    audio_element_set_uri(fatfs_stream_writer, "/sdcard/rec.Wamr"); //needs correct file extension so _fatfs_open() writes file header according to get_type()
#elif defined CONFIG_CHOICE_AMR_NB
    audio_element_set_uri(fatfs_stream_writer, "/sdcard/rec.amr"); //needs correct file extension so _fatfs_open() writes file header according to get_type()
#elif defined CONFIG_CHOICE_OPUS_DEFAULT
    audio_element_set_uri(fatfs_stream_writer, "/sdcard/rec.opus");
#elif defined CONFIG_CHOICE_AAC_DEFAULT
    audio_element_set_uri(fatfs_stream_writer, "/sdcard/rec.aac");
#elif defined CONFIG_CHOICE_ADPCM_DEFAULT
    audio_element_set_uri(fatfs_stream_writer, "/sdcard/rec.ima");
#elif defined CONFIG_CHOICE_WAV_DEFAULT
    audio_element_set_uri(fatfs_stream_writer, "/sdcard/rec.wav"); //needs correct file extension so _fatfs_open() writes file header according to get_type()
#endif

    ESP_LOGI(TAG, "[3.0] Set callback function for audio_elements");
    /**
     * Event handler used here is quite generic and simple one.
     * It just reports state changes of different audio_elements
     * Note that, it is not mandatory to set event callbacks.
     * One may remove entire step [4.0]. Example will still run fine.
     */
#ifdef CONFIG_CHOICE_AMR_WB
    audio_element_set_event_callback(amr_encoder, audio_element_event_handler, NULL);
#elif defined CONFIG_CHOICE_AMR_NB
    audio_element_set_event_callback(amr_encoder, audio_element_event_handler, NULL);
#elif defined CONFIG_CHOICE_OPUS_DEFAULT
    audio_element_set_event_callback(opus_encoder, audio_element_event_handler, NULL);
#elif defined CONFIG_CHOICE_AAC_DEFAULT
    audio_element_set_event_callback(aac_encoder, audio_element_event_handler, NULL);
#elif defined CONFIG_CHOICE_ADPCM_DEFAULT
    audio_element_set_event_callback(adpcm_encoder, audio_element_event_handler, NULL);
#elif defined CONFIG_CHOICE_WAV_DEFAULT
    audio_element_set_event_callback(wav_encoder, audio_element_event_handler, NULL);
#endif
    audio_element_set_event_callback(i2s_stream_reader, audio_element_event_handler, NULL);
    audio_element_set_event_callback(fatfs_stream_writer, audio_element_event_handler, NULL);

    audio_element_set_event_callback(enc_audioelement, audio_element_event_handler, NULL); //encrypted

    ESP_LOGI(TAG, "[4.0] Start audio elements");
    audio_element_run(i2s_stream_reader);

#ifdef CONFIG_CHOICE_AMR_WB
    audio_element_run(amr_encoder);
#elif defined CONFIG_CHOICE_AMR_NB
    audio_element_run(amr_encoder);
#elif defined CONFIG_CHOICE_OPUS_DEFAULT
    audio_element_run(opus_encoder);
#elif defined CONFIG_CHOICE_AAC_DEFAULT
    audio_element_run(aac_encoder);
#elif defined CONFIG_CHOICE_ADPCM_DEFAULT
    audio_element_run(adpcm_encoder);
#elif defined CONFIG_CHOICE_WAV_DEFAULT
    audio_element_run(wav_encoder);
#endif

    //Run (register) encryption process
    ESP_LOGD(TAG, "[4.1] Before run enc element");
    audio_element_run(enc_audioelement); //encrypted
    ESP_LOGD(TAG, "[4.2] After run enc element");

    audio_element_run(fatfs_stream_writer);

    audio_element_resume(i2s_stream_reader, 0, 0);
    
#ifdef CONFIG_CHOICE_AMR_WB
    audio_element_resume(amr_encoder, 0, 0);
#elif defined CONFIG_CHOICE_AMR_NB
    audio_element_resume(amr_encoder, 0, 0);
#elif defined CONFIG_CHOICE_OPUS_DEFAULT
    audio_element_resume(opus_encoder, 0, 0);
#elif defined CONFIG_CHOICE_AAC_DEFAULT
    audio_element_resume(aac_encoder, 0, 0);
#elif defined CONFIG_CHOICE_ADPCM_DEFAULT
    audio_element_resume(adpcm_encoder, 0, 0);
#elif defined CONFIG_CHOICE_WAV_DEFAULT
    audio_element_resume(wav_encoder, 0, 0);
#endif

    //Resume (start) encryption process
    audio_element_resume(enc_audioelement, 0, 0); //encrypted

    audio_element_resume(fatfs_stream_writer, 0, 0); //plain

    /* Record for RECORD_TIME_SECONDS seconds while printing runtime stats. */
    ESP_LOGI(TAG, "[5.0] Record audio for %d seconds", RECORD_TIME_SECONDS);
    for (int i = 1; i <= RECORD_TIME_SECONDS; i++) {
        //vTaskDelay(1000 / portTICK_RATE_MS);
        ESP_LOGI(TAG, "[ * ] Recorded %d seconds...", i);
        get_disk_space("/sdcard");
        get_file_size("/sdcard/rec.opus");
        print_real_time_stats(pdMS_TO_TICKS(1000)); //task stats over a defined nr. of ticks in a second
        ESP_LOGI(TAG, "RB1 filled: %d bytes, RB2 filled: %d bytes", rb_bytes_filled(ringbuf1), rb_bytes_filled(ringbuf2)); //rb utilization stats
        AUDIO_MEM_SHOW(TAG); //heap stats
    }

    ESP_LOGI(TAG, "[6.0] Stop elements and release resources.");

    get_disk_space("/sdcard");

    /* Stop all peripherals before removing the listener */
    esp_periph_set_stop_all(set);

    /* Release all resources */
    audio_element_deinit(i2s_stream_reader);

#ifdef CONFIG_CHOICE_AMR_WB
    audio_element_deinit(amr_encoder);
#elif defined CONFIG_CHOICE_AMR_NB
    audio_element_deinit(amr_encoder);
#elif defined CONFIG_CHOICE_OPUS_DEFAULT
    audio_element_deinit(opus_encoder);
#elif defined CONFIG_CHOICE_AAC_DEFAULT
    audio_element_deinit(aac_encoder);
#elif defined CONFIG_CHOICE_ADPCM_DEFAULT
    audio_element_deinit(adpcm_encoder);
#elif defined CONFIG_CHOICE_WAV_DEFAULT
    audio_element_deinit(wav_encoder);
#endif 
    //Deinit encryption
    audio_element_deinit(enc_audioelement); //encrypted

    audio_element_deinit(fatfs_stream_writer);

    esp_periph_set_destroy(set);

    rb_destroy(ringbuf1);

    //Destroy encryption ringbuffer
    rb_destroy(ringbuf3); //encrypted

    rb_destroy(ringbuf2);
    AUDIO_MEM_SHOW(TAG);
    ESP_LOGI(TAG, "app_main() ended");
}
