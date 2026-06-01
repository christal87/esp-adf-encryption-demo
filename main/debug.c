#include "debug.h"
#include "esp_log.h" //log macro fn, printf() custom formatters
#include "freertos/task.h" //TaskStatus_t, uxTaskGetNumberOfTasks(), uxTaskGetSystemState(), vTaskDelay(), uxTaskGetStackHighWaterMark(), uxTaskPriorityGet()

//static const char *TAG = "DEBUG";

/* Print FreeRTOS task statistics for every task such as run time, percentage, priority, stack high water mark */
esp_err_t print_real_time_stats(TickType_t xTicksToWait) {
    //must have 'configGENERATE_RUN_TIME_STATS' macro enabled
    assert(configGENERATE_RUN_TIME_STATS);

    TaskStatus_t *start_array = NULL, *end_array = NULL;
    UBaseType_t start_array_size, end_array_size;
    uint32_t start_run_time, end_run_time;
    esp_err_t ret;

    //Allocate array to store current task states
    start_array_size = uxTaskGetNumberOfTasks() + ARRAY_SIZE_OFFSET;
    start_array = malloc(sizeof(TaskStatus_t) * start_array_size);
    if (start_array == NULL) {
        ret = ESP_ERR_NO_MEM;
        goto exit;
    }
    //Get current task states
    start_array_size = uxTaskGetSystemState(start_array, start_array_size, &start_run_time);
    if (start_array_size == 0) {
        ret = ESP_ERR_INVALID_SIZE;
        goto exit;
    }

    vTaskDelay(xTicksToWait);

    //Allocate array to store tasks states post delay
    end_array_size = uxTaskGetNumberOfTasks() + ARRAY_SIZE_OFFSET;
    end_array = malloc(sizeof(TaskStatus_t) * end_array_size);
    if (end_array == NULL) {
        ret = ESP_ERR_NO_MEM;
        goto exit;
    }
    //Get post delay task states
    end_array_size = uxTaskGetSystemState(end_array, end_array_size, &end_run_time);
    if (end_array_size == 0) {
        ret = ESP_ERR_INVALID_SIZE;
        goto exit;
    }

    //Calculate total_elapsed_time in units of run time stats clock period.
    uint32_t total_elapsed_time = (end_run_time - start_run_time);
    if (total_elapsed_time == 0) {
        ret = ESP_ERR_INVALID_STATE;
        goto exit;
    }

    printf("| Task            | Priority | Run Time | Percentage | Stack High Water Mark |\n");
    printf("|-----------------|----------|----------|------------|-----------------------|\n");

    //Match each task in start_array to those in the end_array
    for (int i = 0; i < start_array_size; i++) {
        int k = -1;

         //Get stack HWM and prio before marking their handles
        UBaseType_t stack_high_water_mark = uxTaskGetStackHighWaterMark(start_array[i].xHandle);
        UBaseType_t task_priority = uxTaskPriorityGet(start_array[i].xHandle);

        for (int j = 0; j < end_array_size; j++) {
            if (start_array[i].xHandle == end_array[j].xHandle) {
                k = j;
                //Mark that task have been matched by overwriting their handles
                start_array[i].xHandle = NULL;
                end_array[j].xHandle = NULL;
                break;
            }
        }
        //Check if matching task found
        if (k >= 0) {
            uint32_t task_elapsed_time = end_array[k].ulRunTimeCounter - start_array[i].ulRunTimeCounter;
            uint32_t percentage_time = (task_elapsed_time * 100UL) / (total_elapsed_time * portNUM_PROCESSORS);
            printf("| %-15s | %8u | %8" PRIu32 " | %10" PRIu32 "%% | %22u |\n", start_array[i].pcTaskName, task_priority, task_elapsed_time, percentage_time, stack_high_water_mark);
        }
    }

    //Print unmatched tasks
    for (int i = 0; i < start_array_size; i++) {
        if (start_array[i].xHandle != NULL) {
            printf("| %s | Deleted\n", start_array[i].pcTaskName);
        }
    }
    for (int i = 0; i < end_array_size; i++) {
        if (end_array[i].xHandle != NULL) {
            printf("| %s | Created\n", end_array[i].pcTaskName);
        }
    }
    ret = ESP_OK;

exit:    //Common return path
    free(start_array);
    free(end_array);
    return ret;
}
