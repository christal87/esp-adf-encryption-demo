
#ifndef _AUDIO_BOARD_DEFINITION_H_
#define _AUDIO_BOARD_DEFINITION_H_


/**
 * @brief SDCARD Function Definition
 */
#define FUNC_SDCARD_EN            (1)
#define SDCARD_OPEN_FILE_NUM_MAX  5
//#define SDCARD_INTR_GPIO          GPIO_NUM_34
#define SDCARD_INTR_GPIO          GPIO_NUM_21 //card detect

#define ESP_SD_PIN_CLK            GPIO_NUM_14
#define ESP_SD_PIN_CMD            GPIO_NUM_15
#define ESP_SD_PIN_D0             GPIO_NUM_2
#define ESP_SD_PIN_D1             GPIO_NUM_4
#define ESP_SD_PIN_D2             GPIO_NUM_12
#define ESP_SD_PIN_D3             GPIO_NUM_13


/**
 * @brief LED Function Definition
 */
#define FUNC_SYS_LEN_EN           (1)
#define GREEN_LED_GPIO            -1


/**
 * @brief Audio Codec Chip Function Definition
 */
#define FUNC_AUDIO_CODEC_EN       (1)
#define AUXIN_DETECT_GPIO         -1
#define HEADPHONE_DETECT          -1
#define PA_ENABLE_GPIO            -1
#define CODEC_ADC_I2S_PORT        (0)
#define CODEC_ADC_BITS_PER_SAMPLE (32) /* 32-bits */
//#define CODEC_ADC_SAMPLE_RATE     (48000)
#define CODEC_ADC_SAMPLE_RATE     (44100)
#define RECORD_HARDWARE_AEC       (false)
#define BOARD_PA_GAIN             (10) /* Power amplifier gain defined by board (dB) */

extern audio_hal_func_t INMP441_CODEC_DRIVER_HANDLE;

#define AUDIO_CODEC_DEFAULT_CONFIG(){                   \
        .i2s_iface = {                                  \
            .mode = AUDIO_HAL_MODE_MASTER,              \
            .fmt = AUDIO_HAL_I2S_LEFT,                  \
            .samples = AUDIO_HAL_44K_SAMPLES,           \
            .bits = AUDIO_HAL_BIT_LENGTH_32BITS,        \
        },                                              \
};

/**
 * @brief Button Function Definition
 */
#define FUNC_BUTTON_EN            (1)
#define INPUT_KEY_NUM             6
#define BUTTON_REC_ID             -1
#define BUTTON_MODE_ID            -1
#define BUTTON_SET_ID             -1
#define BUTTON_PLAY_ID            -1
#define BUTTON_VOLUP_ID           -1
#define BUTTON_VOLDOWN_ID         -1

#define INPUT_KEY_DEFAULT_INFO() {                      \
     {                                                  \
        .type = PERIPH_ID_BUTTON,                       \
        .user_id = INPUT_KEY_USER_ID_REC,               \
        .act_id = BUTTON_REC_ID,                        \
    },                                                  \
    {                                                   \
        .type = PERIPH_ID_BUTTON,                       \
        .user_id = INPUT_KEY_USER_ID_MODE,              \
        .act_id = BUTTON_MODE_ID,                       \
    },                                                  \
    {                                                   \
        .type = PERIPH_ID_TOUCH,                        \
        .user_id = INPUT_KEY_USER_ID_SET,               \
        .act_id = BUTTON_SET_ID,                        \
    },                                                  \
    {                                                   \
        .type = PERIPH_ID_TOUCH,                        \
        .user_id = INPUT_KEY_USER_ID_PLAY,              \
        .act_id = BUTTON_PLAY_ID,                       \
    },                                                  \
    {                                                   \
        .type = PERIPH_ID_TOUCH,                        \
        .user_id = INPUT_KEY_USER_ID_VOLUP,             \
        .act_id = BUTTON_VOLUP_ID,                      \
    },                                                  \
    {                                                   \
        .type = PERIPH_ID_TOUCH,                        \
        .user_id = INPUT_KEY_USER_ID_VOLDOWN,           \
        .act_id = BUTTON_VOLDOWN_ID,                    \
    }                                                   \
}

#endif
