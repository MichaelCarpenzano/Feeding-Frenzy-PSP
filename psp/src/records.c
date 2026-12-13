#include "savedata.h"
#include <string.h>

/* Only checkpointed state goes into the slot. Gameplay can freely change the
   active profile before a stage ends without leaking it into another save. */
SaveData save_slot;

void records_reset(void){
    save_slot=(SaveData){.unlocked={{1,1},{1,1}},.modernHud=1,.language=-1};
    for(int i=0;i<2;i++)profile_defaults(&save_slot.profiles[i]);
}

static int valid_progress(const unsigned pair[2],unsigned stages){
    return pair[0]-1u<stages && pair[1]-1u<stages;
}

static int valid_awards(const Awards *a){
    return a->ticks<=1080000 && a->sharks<=1000 && a->stars<=1000 && a->mask<=4095;
}

int records_valid(const SaveData *d){
    return profile_valid(&d->profiles[0]) && profile_valid(&d->profiles[1]) &&
           valid_progress(d->unlocked[0],40) && valid_progress(d->unlocked[1],80) &&
           valid_awards(&d->awards) && d->modernHud<=1 &&
           d->language>=-1 && d->language<LANGUAGE_COUNT;
}

void profile_read(Profile *p){*p=save_slot.profiles[0];}
void dc_profile_read(Profile *p){*p=save_slot.profiles[1];}

static int stage_profile(int campaign,const Profile *p){
    if(!profile_valid(p))return 0;
    save_slot.profiles[campaign]=*p;
    return 1;
}
int profile_write(const Profile *p){return stage_profile(0,p);}
int dc_profile_write(const Profile *p){return stage_profile(1,p);}

void records_read(unsigned high[2]){
    memcpy(high,save_slot.best,sizeof save_slot.best);
}
int records_write(const unsigned high[2]){
    memcpy(save_slot.best,high,sizeof save_slot.best);
    return 1;
}

void progress_read(unsigned unlocked[2]){
    memcpy(unlocked,save_slot.unlocked[0],sizeof save_slot.unlocked[0]);
}
void dc_progress_read(unsigned unlocked[2]){
    memcpy(unlocked,save_slot.unlocked[1],sizeof save_slot.unlocked[1]);
}
static int write_progress(int campaign,const unsigned unlocked[2]){
    if(!valid_progress(unlocked,campaign?80:40))return 0;
    unsigned *stored=save_slot.unlocked[campaign];
    for(int i=0;i<2;i++)if(unlocked[i]>stored[i])stored[i]=unlocked[i];
    return 1;
}
int progress_write(const unsigned unlocked[2]){return write_progress(0,unlocked);}
int dc_progress_write(const unsigned unlocked[2]){return write_progress(1,unlocked);}

int hud_style_read(void){return save_slot.modernHud;}
int hud_style_write(int modern){
    if((unsigned)modern>1)return 0;
    save_slot.modernHud=modern;
    return 1;
}

int language_read(void){return save_slot.language;}
int language_write(int id){
    if((unsigned)id>=LANGUAGE_COUNT)return 0;
    save_slot.language=id;
    return 1;
}

void awards_read(Awards *a){*a=save_slot.awards;}
int awards_write(const Awards *a){
    if(!valid_awards(a))return 0;
    save_slot.awards=*a;
    return 1;
}
