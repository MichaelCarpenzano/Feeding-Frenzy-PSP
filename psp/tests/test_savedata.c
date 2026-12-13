#define _POSIX_C_SOURCE 200809L
#include "savedata.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Fake a single PSP slot. A pending write borrows its buffer until completion. */
static unsigned char *disk;
static unsigned length,writes;
static int fail_write,async_write;
static const void *pending;
static char disk_detail[1024],write_detail[1024];
static int missing_background;
static unsigned pending_size,polls;

int platform_load(void *buf,unsigned size,const char **detail){
    if(!length)return 0;
    if(length!=size)return -1;
    memcpy(buf,disk,size);
    *detail=disk_detail;
    return 1;
}

int platform_background_missing(void){return missing_background;}

static void commit(const void *buf,unsigned size){
    if(!length){
        const unsigned char *first=buf;
        assert(!memcmp(first,first+size/2,size/2));
        disk=malloc(size);
        assert(disk);
        length=size;
    }
    assert(length==size);
    memcpy(disk,buf,size);
    strcpy(disk_detail,write_detail);
    missing_background=0;
}

int platform_save(const void *buf,unsigned size,const char *detail){
    assert(detail && strlen(detail)<sizeof write_detail && size && size%2==0 && !pending);
    strcpy(write_detail,detail);
    writes++;
    if(fail_write)return 0;
    if(async_write){
        pending=buf;
        pending_size=size;
        polls=0;
        return SAVE_PENDING;
    }
    commit(buf,size);
    return 1;
}

int platform_poll(void){
    assert(pending);
    if(!polls++)return SAVE_PENDING;
    if(fail_write==SAVE_UNAVAILABLE)return SAVE_UNAVAILABLE;
    if(!fail_write)commit(pending,pending_size);
    pending=NULL;
    if(fail_write)return 0;
    return 1;
}

static void delete_slot(void){
    assert(!pending);
    free(disk);
    disk=NULL;
    length=0;
    disk_detail[0]=0;
}

static void check_pair(void (*read_pair)(unsigned *),unsigned first,unsigned second){
    unsigned pair[2];
    read_pair(pair);
    assert(pair[0]==first && pair[1]==second);
}

static void check_defaults(void){
    Profile expected,actual;
    Awards awards;
    profile_defaults(&expected);
    profile_read(&actual);
    assert(!memcmp(&actual,&expected,sizeof expected));
    dc_profile_read(&actual);
    assert(!memcmp(&actual,&expected,sizeof expected));
    check_pair(records_read,0,0);
    check_pair(progress_read,1,1);
    check_pair(dc_progress_read,1,1);
    awards_read(&awards);
    assert(!awards.mask && !awards.ticks && !awards.sharks && !awards.stars);
    assert(hud_style_read()==1 && language_read()==-1);
}

static void check_clean_save(void){
    assert(savedata_open());
    check_defaults();
    unsigned before=writes;
    /* A saved Classic choice must override the fresh profile's Modern HUD. */
    assert(language_write(0) && hud_style_write(0));
    assert(progress_write((unsigned[]){17,8}));
    assert(records_write((unsigned[]){8000,3300}));
    assert(writes==before && savedata_flush() && writes==before+1);
    assert(savedata_open() && language_read()==0 && hud_style_read()==0);
    check_pair(records_read,8000,3300);
    check_pair(progress_read,17,8);
    assert(progress_write((unsigned[]){6,1}) && language_write(0));
    assert(savedata_flush() && writes==before+1);
    assert(access("ff-language.dat",F_OK)!=0 && access("ff-best.dat",F_OK)!=0);

    assert(progress_write((unsigned[]){2,29}) && language_write(4));
    fail_write=1;
    assert(!savedata_flush() && writes==before+2);
    fail_write=0;
    assert(savedata_flush() && writes==before+3);
    assert(savedata_open() && language_read()==4);
    check_pair(progress_read,17,29);
    assert(savedata_flush() && writes==before+3);

    /* Only the most recent frame was damaged. The retry must have kept
       the previous successful checkpoint as its backup. */
    disk[0]^=1;
    assert(savedata_open() && language_read()==0);
    assert(savedata_flush() && !memcmp(disk,disk+length/2,length/2));
    check_pair(progress_read,17,8);
    assert(language_write(3) && savedata_flush());
    assert(savedata_open() && language_read()==3);
    disk[0]^=1;
    assert(savedata_open() && language_read()==0);
}

static void check_xmb_detail(void){
    delete_slot();
    assert(savedata_open());
    assert(progress_write((unsigned[]){12,7}) && savedata_flush());
    assert(!strcmp(disk_detail,"Original Game\nAdventure: Stage 12\nTime Attack: Stage 7\nFood Bank: 0"));
    assert(dc_progress_write((unsigned[]){80,33}));
    save_slot.profiles[0].foodBank=143;
    save_slot.profiles[1].foodBank=FOOD_MAX;
    assert(savedata_flush());
    const char expected[]="Original Game\nAdventure: Stage 12\nTime Attack: Stage 7\nFood Bank: 143"
                          "\n\nDirector's Cut\nAdventure: Stage 80\nTime Attack: Stage 33\nFood Bank: 10000000";
    assert(!strcmp(disk_detail,expected));

    /* Updating an existing XMB entry must not rotate the previous checkpoint. */
    assert(memcmp(disk,disk+length/2,length/2));
    unsigned char *snapshot=malloc(length);
    assert(snapshot);
    memcpy(snapshot,disk,length);
    strcpy(disk_detail,"Highest stages unlocked\nAdventure 12     Time Attack 7     Food Bank 143");
    unsigned before=writes;
    assert(savedata_open() && writes==before);
    fail_write=1;
    assert(!savedata_flush());
    fail_write=0;
    assert(savedata_flush() && writes==before+2);
    assert(!strcmp(disk_detail,expected) && !memcmp(snapshot,disk,length));
    assert(savedata_open() && savedata_flush() && writes==before+2);
    /* A current description can still be missing the launcher's reef. */
    missing_background=1;
    assert(savedata_open() && savedata_flush() && writes==before+3);
    assert(!missing_background && !memcmp(snapshot,disk,length));
    assert(savedata_open() && savedata_flush() && writes==before+3);
    free(snapshot);
}

static void check_campaigns(void){
    delete_slot();
    assert(savedata_open());
    check_defaults();
    Profile base,expanded,readback;
    const Awards ledger={950,12,34,7};
    Awards awards;
    profile_defaults(&base);
    base.muteMusic=base.muteEffects=base.hideHelp=1;
    base.sensitivity=3;
    profile_feed(&base,4567);
    assert(profile_insert(&base,0,21000,"SEA")==0);
    profile_defaults(&expanded);
    assert(profile_insert(&expanded,1,45000,"REEF")==0);
    profile_feed(&expanded,2345);

    assert(profile_write(&base) && dc_profile_write(&expanded));
    assert(records_write((unsigned[]){22000,19000}));
    assert(progress_write((unsigned[]){12,21}));
    assert(dc_progress_write((unsigned[]){80,49}));
    assert(awards_write(&ledger) && hud_style_write(1) && language_write(7));
    assert(savedata_flush() && length);

    /* A base-only session saves without opening expansion data. */
    assert(savedata_open() && language_read()==7 && hud_style_read()==1);
    profile_read(&readback);
    assert(!memcmp(&base,&readback,sizeof base));
    check_pair(records_read,22000,19000);
    check_pair(progress_read,12,21);
    awards_read(&awards);
    assert(!memcmp(&awards,&ledger,sizeof awards));
    assert(language_write(2) && savedata_flush());
    assert(savedata_open() && language_read()==2);
    dc_profile_read(&readback);
    assert(!memcmp(&expanded,&readback,sizeof expanded));
    check_pair(dc_progress_read,80,49);
    assert(dc_progress_write((unsigned[]){1,70}) && savedata_flush());
    assert(savedata_open());
    check_pair(dc_progress_read,80,70);
    check_pair(progress_read,12,21);

    /* The PSP utility deletes both campaigns together. */
    delete_slot();
    assert(savedata_open());
    check_defaults();
    assert(language_write(0) && savedata_flush() && savedata_open());
    assert(language_read()==0);
    check_pair(records_read,0,0);
}

static void check_async(void){
    delete_slot();
    assert(savedata_open());
    unsigned before=writes;
    async_write=1;
    assert(language_write(1) && savedata_request());
    assert(pending && writes==before+1);
    assert(savedata_tick() && pending);
    /* A second transition can arrive before the first checkpoint finishes.
       Changes must not overwrite the buffer currently owned by the PSP. */
    assert(language_write(5) && savedata_request());
    for(int i=0;i<8 && (pending || writes<before+2);i++)assert(savedata_tick());
    assert(!pending && writes==before+2);
    assert(savedata_open() && language_read()==5);
    disk[0]^=1;
    assert(savedata_open() && language_read()==1);

    /* Home waits for an in-flight save, even when no more frames will run. */
    assert(language_write(6) && savedata_request() && pending);
    assert(savedata_flush() && !pending);
    assert(savedata_open() && language_read()==6);
    assert(language_write(7) && savedata_request() && pending);
    fail_write=1;
    assert(!savedata_flush() && !pending);
    fail_write=0;
    assert(savedata_flush() && !pending);
    assert(savedata_open() && language_read()==7);
    async_write=0;
}

static void check_damaged_slot(void){
    delete_slot();
    assert(savedata_open());
    assert(records_write((unsigned[]){75000,46000}));
    assert(savedata_flush() && length);
    unsigned before=writes;
    length--;
    assert(!savedata_open());
    language_write(3);
    savedata_flush();
    assert(writes==before);
    length++;
    assert(savedata_open());
    check_pair(records_read,75000,46000);
    /* A damaged slot must not be replaced by defaults. */
    memset(disk,0,length);
    assert(!savedata_open());
    language_write(4);
    savedata_flush();
    assert(writes==before);
}

static void check_stalled_utility(void){
    delete_slot();
    assert(savedata_open());
    async_write=1;
    assert(language_write(2) && savedata_request());
    fail_write=SAVE_UNAVAILABLE;
    assert(!savedata_flush() && pending);
    void *snapshot=malloc(pending_size);
    assert(snapshot);
    memcpy(snapshot,pending,pending_size);
    unsigned before=writes;
    assert(language_write(4) && !savedata_request() && !savedata_flush());
    assert(writes==before && !memcmp(snapshot,pending,pending_size));
    free(snapshot);
    pending=NULL;
}

int main(void){
    char dir[]="/tmp/ff-savedata-XXXXXX";
    assert(mkdtemp(dir) && !chdir(dir));
    check_clean_save();
    check_xmb_detail();
    check_campaigns();
    check_async();
    check_damaged_slot();
    check_stalled_utility();
    delete_slot();
    assert(!chdir("/tmp") && !rmdir(dir));
    puts("PASS: PSP saves, background writes, retry, backups, campaign isolation and XMB deletion");
}
