/* Simulation and renderer both include this file. The timer is a purely
   visual state, independent of facing, mouth collision and bite timing. */
#ifndef FF_FISH_TURN_H
#define FF_FISH_TURN_H
#include "sprites.h"

/* 406536..4065A9 selects the turn cycle. 4460E0 sets its zero-based
   starting frame to 3 for the player, 0 otherwise. At 30 Hz the two rates
   (20 and 10 fps) advance by two or one thirds of a frame per update.
   A timer of zero means no active turn. */
static inline int fish_turn(int timer,int before,int after,int sprite,int player){
    if((unsigned)sprite>SPR_TUNA)return 0;
    if(before!=after)return player?10:1;
    if(!timer)return 0;
    timer+=player?2:1;
    return timer<=3*(sprite==SPR_MINNOW?7:5)?timer:0;
}
#endif

#if defined(FF_ART_H) && !defined(FF_FISH_ACTION_H)
#define FF_FISH_ACTION_H
/* The caller draws the normal swim cycle if this species has no idle
   sequence. Preserve the originating canvas scale after transparent trim. */
static int draw_fish_action(int sprite,int skin,int turn,int idle,int ticks,
                            float x,float y,float scale,int dir,unsigned color){
    if((!turn&&!idle) || (unsigned)sprite>SPR_TUNA)return 0;
    const FishActions *a=&ART_FISH_ACTIONS[skin?SPR_COUNT+skin:sprite];
    int index;
    if(turn){
        int frame=(turn-1)/3;
        if(frame>=a->turns)return 0;
        index=a->turn+frame;
    }else{
        if(!a->idles)return 0;
        /* 406EDC sets the idle loop to 8 fps. */
        index=a->idle+(int)(((unsigned)ticks%(HZ*a->idles))*8/HZ)%a->idles;
    }
    const FishPose *pose=&ART_FISH_POSES[index];
    image(pose->art,x,y,scale*pose->scale,dir,color);
    return 1;
}
#endif
