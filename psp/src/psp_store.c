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
static void *icon;
static unsigned iconSize;

/* Use the icon already supplied by the player's installation. PBP offsets
   1 and 2 delimit ICON0.PNG. A missing icon must never prevent saving. */
static void load_icon(void){
    uint32_t header[10];
    FILE *fp=fopen("EBOOT.PBP","rb");
    if(!fp)return;
    if(fread(header,sizeof header,1,fp)==1 && !memcmp(header,"\0PBP",4) &&
       header[3]>=sizeof header && header[4]>header[3] &&
       header[4]-header[3]<=65536 && !fseek(fp,header[3],SEEK_SET)){
        unsigned size=header[4]-header[3];
        void *png=malloc(size);
        if(png && size>=8 && fread(png,size,1,fp)==1 && !memcmp(png,"\x89PNG\r\n\x1a\n",8)){
            icon=png;
            iconSize=size;
        }else free(png);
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

static int missing_slot(void){
    /* A partial save can report NO_DATA too. Only create a new game if
       the directory itself is absent on the active device. */
    char folder[]="ms0:/PSP/SAVEDATA/" GAME_ID SLOT;
    char cwd[512];
    if(getcwd(cwd,sizeof cwd) && !strncmp(cwd,"ef0:",4))memcpy(folder,"ef0",3);
    SceIoStat stat;
    return (unsigned)sceIoGetstat(folder,&stat)==0x80010002u;
}

int platform_load(void *buf,unsigned size){
    if(unavailable)return -1;
    if(!icon)load_icon();
    prepare(PSP_UTILITY_SAVEDATA_AUTOLOAD,buf,size);
    if(sceUtilitySavedataInitStart(&params)<0)return -1;
    int result;
    do{
        sceKernelDelayThread(2000);
        result=platform_poll();
    }while(result==SAVE_PENDING);
    if(result==1 && params.dataSize==size)return 1;
    if(!unavailable && closing && (unsigned)params.base.result==0x80110307u && missing_slot())return 0;
    return -1;
}

int platform_save(const void *buf,unsigned size,const SaveData *data){
    if(unavailable)return SAVE_UNAVAILABLE;
    prepare(PSP_UTILITY_SAVEDATA_AUTOSAVE,(void *)buf,size);
    params.overwrite=1;
    params.dataSize=size;
    params.icon0FileData.buf=icon;
    params.icon0FileData.bufSize=params.icon0FileData.size=iconSize;
    PspUtilitySavedataSFOParam *sfo=&params.sfoParam;
    strcpy(sfo->title,SAVE_TITLE);
    strcpy(sfo->savedataTitle,"Progress, scores and settings");
    char expanded[96]="";
    if(data->unlocked[1][0]>1 || data->unlocked[1][1]>1 || data->profiles[1].foodBank)
        snprintf(expanded,sizeof expanded,"\nDirector's Cut\nAdventure %u     Time Attack %u     Food Bank %u",
                 data->unlocked[1][0],data->unlocked[1][1],data->profiles[1].foodBank);
    snprintf(sfo->detail,sizeof sfo->detail,
             "Highest stages unlocked\nAdventure %u     Time Attack %u     Food Bank %u%s",
             data->unlocked[0][0],data->unlocked[0][1],data->profiles[0].foodBank,expanded);
    sfo->parentalLevel=1;
    return sceUtilitySavedataInitStart(&params)==0?SAVE_PENDING:0;
}
