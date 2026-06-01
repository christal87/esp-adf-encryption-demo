#include "esp_log.h" //log macro fn
#include "esp_err.h" //idf error type
#include "esp_timer.h" //debug log esp_timer

#include "ff.h" //FATFS, WORD, DWORD, FRESULT, f_getfree()
#include <sys/stat.h> //stat()
//#include <stdio.h>

//TODO: error handling

static const char *TAG = "FS_MANAGEMENT";

/* Get the total and free disk space in bytes */
void get_disk_space(const char *mount_point) {

    //Preprocessor condition suppressed unused variable warning errors
    #ifdef FF_MULTI_PARTITION
        (void)VolToPart;
    #endif

    #if FF_USE_LFN == 0 || FF_FS_EXFAT == 0
        typedef uint64_t QWORD __attribute__((unused));
        typedef WORD WCHAR __attribute__((unused));
    #endif
    
    FATFS *fs;
    //DWORD fre_clust, fre_sect, tot_sect;
    DWORD fre_clust;
    uint64_t fre_sect, tot_sect;

    //Get free clusters and a pointer to the file system object
    FRESULT res = f_getfree(mount_point, &fre_clust, &fs);
    if (res != FR_OK) {
        ESP_LOGE(TAG, "get_disk_space(): failed to get free clusters, error (%d)", res);
        return;
    }

    //Calculate total and free sectors
    //tot_sect = (fs->n_fatent - 2) * fs->csize;
    tot_sect = ((uint64_t)(fs->n_fatent - 2)) * fs->csize;
    //fre_sect = fre_clust * fs->csize;
    fre_sect = ((uint64_t)fre_clust) * fs->csize;

    //Assuming 512 bytes per sector (common for SD cards)
    //uint32_t sector_size = 512;
    //uint32_t sector_size = FATFS_SECTOR_SIZE;
    WORD sector_size = FF_MIN_SS;
    #if FF_MAX_SS != FF_MIN_SS
        sector_size = fs->ssize;
    #endif

    //Calculate total and free space in bytes
    uint64_t total_space = (uint64_t)tot_sect * sector_size;
    uint64_t free_space = (uint64_t)fre_sect * sector_size;

    ESP_LOGI(TAG, "get_disk_space(): total space is %llu bytes", total_space);
    ESP_LOGI(TAG, "get_disk_space(): free space is %llu bytes", free_space);
}

/* Get the size of a file */
void get_file_size(const char *file_path) {
    struct stat st;
    if (stat(file_path, &st) == 0) {
        //printf("File size: %ld bytes\n", st.st_size);
        ESP_LOGI(TAG, "get_file_size(): file size is %lu bytes", st.st_size);
    } else {
        //perror("Failed to get file stats");
        ESP_LOGD(TAG, "get_file_size(): failed to get file stats");
        return;
    }
}

/*void get_next_path(const char *path) {
}*/
