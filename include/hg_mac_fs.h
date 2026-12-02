#ifndef HG_MAC_FS_H
#define HG_MAC_FS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

int         hg_mac_stat_info(const char *path, int *out_is_dir, int *out_is_reg, uint64_t *out_size);
void       *hg_mac_opendir(const char *path);
const char *hg_mac_readdir_name(void *dirp);
int         hg_mac_closedir(void *dirp);
int         hg_mac_mkdir(const char *path);
int         hg_mac_rmdir(const char *path);

#ifdef __cplusplus
}
#endif

#endif /* HG_MAC_FS_H */
