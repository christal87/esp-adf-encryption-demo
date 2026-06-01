#ifndef _FS_MANAGEMENT_H
#define _FS_MANAGEMENT_H

#ifdef __cplusplus
extern "C" {
#endif

/* linux vfat tested file size limit: 4293999998 bytes max */
/* elm-chan fatfs tested file size limit: ? bytes max */
/* linux vfat tested entry count limit: 65533 max */
/* elm-chan fatfs tested entry count limit: 65534 max (get's real slow above ~2500-3000 entries per directory) */

#define STATS_RATE_MS 1000 //file size check interval in msecs

//FAT32 optimized limits
#define MAX_PATH_LEN 4096 //chars (bytes)
#define MAX_DIR_COUNT 3
#define MAX_FILES_PER_DIR 10
#define MAX_NAME_LENGTH 8 //chars (bytes) -> no LFN, 8.3
#define MAX_EXT_LENGTH 3 //chars (bytes) -> no LFN, 8.3
#define MAX_FILE_SIZE 4293999998 //bytes, TODO: test for SFN & LFN

void get_disk_space(const char *mount_point);
void get_file_size(const char *file_path);
//void get_next_path(const char *path);

#ifdef __cplusplus
}
#endif

#endif
