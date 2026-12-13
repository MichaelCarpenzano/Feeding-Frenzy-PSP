#include "savedata.h"
#include <pspiofilemgr.h>
#include <pspthreadman.h>
#include <psputility.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* The scripted QA program deliberately unlocks stages. Never share its
   Memory Stick entry with the playable build. */
#ifdef FF_SMOKE
#define GAME_ID "FFQA00001"
#define SAVE_TITLE "Feeding Frenzy QA"
#else
#define GAME_ID "FFPS00001"
#define SAVE_TITLE "Feeding Frenzy"
#endif
#define SLOT "DATA00"

static SceUtilitySavedataParam params __attribute__((aligned(64)));
static unsigned started;
static int closing,unavailable;
static PspUtilitySavedataFileData icon,background;

/* The utility borrows these buffers until the asynchronous save completes. */
static PspUtilitySavedataFileData read_png(FILE *fp,unsigned start,unsigned end,unsigned limit){
    PspUtilitySavedataFileData image={0};
    if(start<40 || end<=start || end-start<8 || end-start>limit || fseek(fp,start,SEEK_SET))
        return image;
    unsigned size=end-start;
    void *png=malloc(size);
    if(png && fread(png,1,size,fp)==size && !memcmp(png,"\x89PNG\r\n\x1a\n",8)){
        image.buf=png;
        image.bufSize=image.size=size;
    }else free(png);
    return image;
}

static void load_artwork(void){
    uint32_t header[10];
    FILE *fp=fopen("EBOOT.PBP","rb");
    if(!fp)return;
    long end;
    if(fread(header,sizeof header,1,fp)==1 && !memcmp(header,"\0PBP",4) &&
       !fseek(fp,0,SEEK_END) && (end=ftell(fp))>0){
        /* Both XMB views share PIC1. Only the save icon needs a padded copy. */
        if(!icon.buf && header[9]>header[8])
            icon=read_png(fp,header[9],end,65536);
        if(!background.buf && header[7]<=header[8] && header[8]<=(unsigned)end)
            background=read_png(fp,header[6],header[7],512*1024);
    }
    fclose(fp);
}

static void prepare(PspUtilitySavedataMode mode,void *buf,unsigned size){
    memset(&params,0,sizeof params);
    params.base.size=sizeof params;
    sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_LANGUAGE,&params.base.language);
    sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_BUTTON_SWAP,&params.base.buttonSwap);
    params.base.graphicsThread=0x11;
    params.base.accessThread=0x13;
    params.base.fontThread=0x12;
    params.base.soundThread=0x10;
    params.mode=mode;
    params.secureVersion=1;
    strcpy(params.gameName,GAME_ID);
    strcpy(params.saveName,SLOT);
    strcpy(params.fileName,"DATA.BIN");
    params.dataBuf=buf;
    params.dataBufSize=size;
    closing=0;
    started=sceKernelGetSystemTimeLow();
}

int platform_poll(void){
    int status=sceUtilitySavedataGetStatus();
    switch(status){
    case PSP_UTILITY_DIALOG_INIT:break;
    case PSP_UTILITY_DIALOG_VISIBLE:sceUtilitySavedataUpdate(1);break;
    case PSP_UTILITY_DIALOG_QUIT:
        if(!closing && sceUtilitySavedataShutdownStart()>=0)closing=1;
        break;
    case PSP_UTILITY_DIALOG_FINISHED:
        sceUtilitySavedataGetStatus();
        /* fall through */
    case PSP_UTILITY_DIALOG_NONE:
        return closing && params.base.result==0;
    default:unavailable=1;return SAVE_UNAVAILABLE;
    }
    if(sceKernelGetSystemTimeLow()-started>30000000u){
        /* Do not recycle buffers still owned by a stalled utility. */
        unavailable=1;
        return SAVE_UNAVAILABLE;
    }
    return SAVE_PENDING;
}

static unsigned slot_stat(int picture,SceIoStat *stat){
    char path[64]="ms0:/PSP/SAVEDATA/" GAME_ID SLOT;
    char cwd[512];
    if(getcwd(cwd,sizeof cwd) && !strncmp(cwd,"ef0:",4))memcpy(path,"ef0",3);
    if(picture)strcat(path,"/PIC1.PNG");
    return (unsigned)sceIoGetstat(path,stat);
}

int platform_background_missing(void){
    if(!background.buf)return 0;
    SceIoStat stat;
    unsigned result=slot_stat(1,&stat);
    return result==0x80010002u || (!result && stat.st_size!=background.size);
}

int platform_load(void *buf,unsigned size,const char **detail){
    if(unavailable)return -1;
    if(!icon.buf || !background.buf)load_artwork();
    prepare(PSP_UTILITY_SAVEDATA_AUTOLOAD,buf,size);
    if(sceUtilitySavedataInitStart(&params)<0)return -1;
    int result;
    do{
        sceKernelDelayThread(2000);
        result=platform_poll();
    }while(result==SAVE_PENDING);
    if(result==1 && params.dataSize==size){
        params.sfoParam.detail[sizeof params.sfoParam.detail-1]=0;
        *detail=params.sfoParam.detail;
        return 1;
    }
    /* A partial save can report NO_DATA too. Only create a slot when
       its directory is actually missing. */
    SceIoStat stat;
    if(!unavailable && closing && (unsigned)params.base.result==0x80110307u &&
       slot_stat(0,&stat)==0x80010002u)return 0;
    return -1;
}

int platform_save(const void *buf,unsigned size,const char *detail){
    if(unavailable)return SAVE_UNAVAILABLE;
    prepare(PSP_UTILITY_SAVEDATA_AUTOSAVE,(void *)buf,size);
    params.overwrite=1;
    params.dataSize=size;
    params.icon0FileData=icon;
    params.pic1FileData=background;
    PspUtilitySavedataSFOParam *sfo=&params.sfoParam;
    strcpy(sfo->title,SAVE_TITLE);
    strcpy(sfo->savedataTitle,"Progress, scores and settings");
    snprintf(sfo->detail,sizeof sfo->detail,"%s",detail);
    sfo->parentalLevel=1;
    return sceUtilitySavedataInitStart(&params)==0?SAVE_PENDING:0;
}
