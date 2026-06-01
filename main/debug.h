#ifndef _DEBUG_H
#define _DEBUG_H

#ifdef __cplusplus
extern "C" {
#endif

#include "esp_err.h" //idf error type
#include "freertos/FreeRTOS.h" //TickType_t

#define ARRAY_SIZE_OFFSET   5   //Increase this if print_real_time_stats returns prematurely
esp_err_t print_real_time_stats(TickType_t xTicksToWait);

#ifdef __cplusplus
}
#endif

#endif