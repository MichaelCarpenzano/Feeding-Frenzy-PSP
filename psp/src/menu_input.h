#pragma once
#include "game.h"

/* Latch physical edges between simulation ticks. The stage map alone repeats
   a held D-pad direction, and only after a fresh press on that screen. */
typedef struct {
    unsigned pending,repeat;
    int delay;
} MenuInput;

static inline unsigned take_presses(MenuInput *input,Scene scene,unsigned held){
    unsigned key=input->pending;
    input->pending=0;
    unsigned direction=held&(PREV|NEXT|UP|CHANGE);
    if(scene!=SELECT_STAGE||!direction||(direction&(direction-1))){
        input->repeat=0;
    }else if(key||direction!=input->repeat){
        /* A physical confirmation always takes priority over a scheduled repeat. */
        input->repeat=key==direction?direction:0;
        input->delay=HZ*2/5;
    }else if(!--input->delay){
        input->delay=HZ/5;
        return direction;
    }
    return key;
}
