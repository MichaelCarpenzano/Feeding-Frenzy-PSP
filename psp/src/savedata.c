#include "savedata.h"
#include <stdint.h>
#include <string.h>
#ifdef __PSP__
#include <pspthreadman.h>
#endif

/* DATA.BIN contains two independent checkpoints in one XMB entry. Both
   PSP and the host tests use little-endian, 32-bit words. */
typedef struct {
    char format[4];
    uint32_t checksum;
    SaveData state;
} Checkpoint;
_Static_assert(sizeof(Profile)==436 && sizeof(Checkpoint)==928,"FFS1 layout changed");

static Checkpoint file[2] __attribute__((aligned(64)));
static Checkpoint committed;
static enum { BLOCKED, WRITABLE, STALLED } accessMode;
static int busy,repair;

static uint32_t checksum(const SaveData *data){
    const unsigned char *bytes=(const unsigned char *)data;
    uint32_t hash=2166136261u;
    for(size_t i=0;i<sizeof *data;i++)hash=(hash^bytes[i])*16777619u;
    return hash;
}

static int valid(const Checkpoint *c){
    return !memcmp(c->format,"FFS1",4) && c->checksum==checksum(&c->state) &&
           records_valid(&c->state);
}

int savedata_open(void){
    if(busy || accessMode==STALLED)return 0;
    records_reset();
    accessMode=BLOCKED;
    repair=0;
    committed=(Checkpoint){0};
    int result=platform_load(file,sizeof file);
    if(result<0)return 0;
    if(result){
        int primary=valid(&file[0]),backup=valid(&file[1]);
        if(!primary && !backup)return 0;
        repair=!primary || !backup;
        committed=file[primary?0:1];
        save_slot=committed.state;
    }
    accessMode=WRITABLE;
    return 1;
}

static int complete(int result){
    busy=result==SAVE_PENDING;
    if(result==SAVE_UNAVAILABLE)accessMode=STALLED;
    if(result==1){
        committed=file[0];
        repair=0;
    }
    return result>0;
}

int savedata_request(void){
    if(accessMode!=WRITABLE)return 0;
    if(busy)return 1; /* The utility still owns file. Recheck on completion. */
    if(!repair && !memcmp(&save_slot,&committed.state,sizeof save_slot))return 1;
    if(!records_valid(&save_slot))return 0;
    file[0]=(Checkpoint){{'F','F','S','1'},checksum(&save_slot),save_slot};
    file[1]=committed.format[0]?committed:file[0];
    return complete(platform_save(file,sizeof file,&file[0].state));
}

int savedata_tick(void){
    if(!busy)return 1;
    if(!complete(platform_poll()))return 0;
    return busy || savedata_request();
}

int savedata_flush(void){
    if(!savedata_request())return 0;
    while(busy){
#ifdef __PSP__
        sceKernelDelayThread(2000);
#endif
        if(!savedata_tick())return 0;
    }
    return 1;
}
