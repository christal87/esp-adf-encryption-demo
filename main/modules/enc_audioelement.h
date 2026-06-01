#ifndef _ENC_AUDIOELEMENT_H_
#define _ENC_AUDIOELEMENT_H_

#include "audio_error.h"
#include "audio_element.h"
#include "audio_common.h"

#ifdef __cplusplus
extern "C" {
#endif

/* process task and encryption settings */
typedef struct {
    audio_stream_type_t     type;           /*!< Stream type */
    int                     buf_sz;         /*!< Audio Element Buffer size */
    int                     out_rb_size;    /*!< Size of output ringbuffer */
    int                     task_stack;     /*!< Task stack size */
    int                     task_core;      /*!< Task running in core (0 or 1) */
    int                     task_prio;      /*!< Task priority (based on freeRTOS priority) */
    bool                    ext_stack;      /*!< Allocate stack on extern ram */
    char                    *key;           /*!< 256-bit encryption key */
    int                     key_len;        /*!< key length in bytes */
    char                    *salt;          /*!< 128-bit salt of the encryption key */
    int                     salt_len;       /*!< salt length in bytes */
    char                    *iv;            /*!< 128-bit initialization vector */
    int                     iv_len;         /*!< iv length in bytes */
} enc_stream_cfg_t;

#define ENC_STREAM_BUF_SIZE        (4 * 1024)
//#define ENC_STREAM_BUF_SIZE        (8 * 1024)
#define ENC_STREAM_TASK_STACK      (4 * 1024)
#define ENC_STREAM_TASK_CORE       (0)
//#define ENC_STREAM_TASK_PRIO       (5)
#define ENC_STREAM_TASK_PRIO       (10)
#define ENC_STREAM_RINGBUFFER_SIZE (8 * 1024)
//#define ENC_STREAM_RINGBUFFER_SIZE (16 * 1024)

/* process task and encryption defaults */
#define ENC_STREAM_CFG_DEFAULT() {                   \
    .type               = AUDIO_STREAM_NONE,         \
    .buf_sz             = ENC_STREAM_BUF_SIZE,       \
    .out_rb_size        = ENC_STREAM_RINGBUFFER_SIZE,\
    .task_stack         = ENC_STREAM_TASK_STACK,     \
    .task_prio          = ENC_STREAM_TASK_PRIO,      \
    .task_core          = ENC_STREAM_TASK_CORE,      \
    .ext_stack          = false,                     \
    .key                = NULL,                      \
    .key_len            = 0,                        \
    .salt               = NULL,                      \
    .salt_len           = 0,                        \
    .iv                 = NULL,                      \
    .iv_len             = 0,                        \
}

audio_element_handle_t enc_stream_init(enc_stream_cfg_t *config);

#ifdef __cplusplus
}
#endif

#endif