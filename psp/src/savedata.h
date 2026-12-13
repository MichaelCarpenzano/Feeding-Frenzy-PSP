#pragma once
#include "profile.h"
#include "records.h"

/* These indices remain fixed when the active campaign changes. */
typedef struct {
    Profile profiles[2];
    unsigned unlocked[2][2],best[2];
    Awards awards;
    unsigned modernHud;
    int language;
} SaveData;

extern SaveData save_slot;
void records_reset(void);
int records_valid(const SaveData *data);
int profile_valid(const Profile *p);

/* Open once before session_load. Request one write per changed checkpoint,
   pump the utility between frames and finish outstanding writes on Home. */
int savedata_open(void);
int savedata_request(void);
int savedata_tick(void);
int savedata_flush(void);

/* Load returns 1, 0 for a missing slot, or -1 on error. The loaded XMB
   detail, when available, is valid until the next utility call.
   Save and poll return 1 on success, 0 on a retryable error, or one of
   these values while the firmware may still own the transfer buffers. */
enum { SAVE_UNAVAILABLE=-1, SAVE_PENDING=2 };
int platform_load(void *buf,unsigned size,const char **detail);
int platform_background_missing(void);
int platform_save(const void *buf,unsigned size,const char *detail);
int platform_poll(void);
