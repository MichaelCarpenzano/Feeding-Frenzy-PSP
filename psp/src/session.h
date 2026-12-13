#pragma once
#include "game.h"
#include "achievements.h"
#include "records.h"

/* The PSP uses the standard stick gain set by game_init. */
static void session_load(Game *g,Profile *p,unsigned best[2]){
    records_read(best);
    profile_read(p);
    g->profile=p;
    g->foodBank=p->foodBank;
    g->muteEffects=p->muteEffects;g->muteMusic=p->muteMusic;g->hideHelp=p->hideHelp;
    g->modernHud=hud_style_read();
    int saved=language_read();
    g->languageChosen=saved>=0;
    g->language=g->languageChosen?saved:0;
    progress_read(g->unlocked);
    if(g->directorsCutInstalled){
        static Profile dc;
        dc_profile_read(&dc);
        g->otherProfile=&dc;
        dc_progress_read(g->otherUnlocked);
    }
    restore_awards(g,best);
    g->selected=g->unlocked[0];
}

static int save_options(const Game *g){
    Profile *p=g->profile;
    int ok=!g->hudAvailable || hud_style_write(g->modernHud);
    if(g->languages>1)ok&=language_write(g->language);
    if(p->muteMusic==(unsigned)g->muteMusic&&p->muteEffects==(unsigned)g->muteEffects&&
       p->hideHelp==(unsigned)g->hideHelp)return ok;
    Profile updated=*p;
    updated.muteMusic=g->muteMusic;updated.muteEffects=g->muteEffects;
    updated.hideHelp=g->hideHelp;
    if(!profile_write(&updated))return 0;
    *p=updated;
    return ok;
}

/* Opening Pause and resuming a stage never count as finishing it. */
static int save_transition(const Game *g,Scene before,unsigned best[2]){
    int ended=g->scene==LOST;
    int finished=before==CLEARING&&(g->scene==CLEARED||g->scene==SAVER);
    int left_outro=ended&&before==PAUSE&&g->pausedFrom!=PLAY;
    int ok=1;
    if(before==SPLASH && g->scene==TITLE && g->languages>1)return language_write(g->language);
    if(before==OPTIONS)return save_options(g);
    if(g->expanded){
        if((before==ENTRY&&g->scene==SCORES)||finished||left_outro)ok&=dc_profile_write(g->profile);
        if(finished||left_outro)ok&=dc_progress_write(g->unlocked);
        return ok;
    }
    if(finished||ended||(g->scene==PAUSE&&before!=CONTROLS))ok&=awards_write(&g->awards);
    if((before==ENTRY&&g->scene==SCORES)||finished||left_outro)ok&=profile_write(g->profile);
    if(finished||left_outro)ok&=progress_write(g->unlocked);
    if((ended||finished)&&(unsigned)g->score>best[g->timed]){
        unsigned candidate[2]={best[0],best[1]};
        candidate[g->timed]=g->score;
        if(records_write(candidate))best[g->timed]=candidate[g->timed];
        else ok=0;
    }
    return ok;
}
