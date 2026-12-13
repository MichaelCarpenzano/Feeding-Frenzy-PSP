#pragma once
#include "game.h"

/* Index order matches Xbox ach_1..12 and the corresponding English icons. */
enum { ACH_HOURS, ACH_ANDY, ACH_LEON, ACH_EDDIE, ACH_JD, ACH_ORVILLE,
       ACH_TIMED, ACH_SHARKS, ACH_STARS, ACH_POINTS, ACH_BANK, ACH_FANATIC, ACH_COUNT };
enum { ACH_PLAY_TICKS=10*3600*HZ, ACH_CATCHES=1000, ACH_SCORE=300000, ACH_FOOD=40000 };

static inline void earn(Game *g,int index){
    if(g->expanded)return;
    unsigned bit=1u<<index;
    if(!(g->awards.mask&bit)){
        g->awards.mask|=bit;
        g->newAwards|=bit;
    }
}
static inline void bank_awards(Game *g){
    if(profile_food_rank(g->foodBank)==20)earn(g,ACH_FANATIC);
    if(g->foodBank>=ACH_FOOD)earn(g,ACH_BANK);
}
static inline void chapter_awards(Game *g){
    if(g->expanded)return;
    if(g->stage%8==0)earn(g,ACH_ANDY+g->stage/8-1);
    if(g->timed&&g->stage==STAGES)earn(g,ACH_TIMED);
    bank_awards(g);
}
static inline unsigned top_score(const Game *g,const unsigned best[2]){
    unsigned high=best[0]>best[1]?best[0]:best[1];
    if(g->profile)for(int mode=0;mode<2;mode++){
        unsigned n=g->profile->table[mode][0].score;
        if(n>high)high=n;
    }
    return high;
}
static inline void restore_awards(Game *g,const unsigned best[2]){
    awards_read(&g->awards);
    /* An unlocked stage proves its predecessor was cleared. Stage 40 being
       selectable does not prove either campaign was completed. */
    for(unsigned i=0;i<4;i++){
        unsigned last=(i+1)*8;
        if(g->unlocked[0]>last || g->unlocked[1]>last)earn(g,ACH_ANDY+i);
    }
    if(top_score(g,best)>=ACH_SCORE)earn(g,ACH_POINTS);
    if(g->awards.ticks>=ACH_PLAY_TICKS)earn(g,ACH_HOURS);
    if(g->awards.sharks>=ACH_CATCHES)earn(g,ACH_SHARKS);
    if(g->awards.stars>=ACH_CATCHES)earn(g,ACH_STARS);
    bank_awards(g);
    g->newAwards=0; /* Existing records appear in the gallery without interrupting boot. */
}
static inline int award_notice(const Game *g){
    /* Wait until the clock has stopped. Never take input away during play. */
    if(g->newAwards&&(g->scene==CLEARED||g->scene==LOST||g->scene==SAVER))
        for(int i=0;i<ACH_COUNT;i++)if(g->newAwards&(1u<<i))return i;
    return -1;
}
