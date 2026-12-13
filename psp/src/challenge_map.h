#pragma once
#include "game.h"
#include <math.h>

/* The same 640x480 map scale as the regular stage selector. Camera
   coordinates are the top-left corner in zoomed display pixels. */
#define MAP_ZOOM 1.125f
enum { CHART_TRAVEL=22 };
typedef struct {float left,top,zoom; int right,cardY;} ChallengeView;

static inline float chart_bound(float x,float limit){
    return fmaxf(0,fminf(x,limit));
}
static inline ChallengeView challenge_view(const Game *g,float fraction){
    /* Center of the arrow and fish together, in infoFrame2..10 order.
       Keep the instructions on the opposite side from the target. */
    static const short focus[][2]={
        {240,260},{491,368},{512,287},{570,145},{443,118},
        {156,286},{386,365},{491,370},{272,202}
    };
    unsigned i=stage_meta(g->stage)->panel-1u;
    if(i>=sizeof focus/sizeof *focus)i=0;
    /* The two northern targets share the viewport with the printed
       logo. Keep that coast at native 1:1 and place the card below it.
       Elsewhere the stage-selector zoom leaves the title off screen. */
    int north=i==3 || i==4, right=focus[i][0]<320;
    float zoom=north?1.f:MAP_ZOOM;
    float left=roundf(chart_bound(focus[i][0]*zoom-(right?134:346),640*zoom-480));
    float top=north?0:fmaxf(110,roundf(chart_bound(focus[i][1]*zoom-141,480*zoom-272)));
    /* Ease toward the arrow in 22 ticks, as on the loading map. Keep
       southern fish clear of the fixed Back prompt during arrival. */
    float t=fminf(1,(g->mapTicks+fraction)/CHART_TRAVEL);
    float blend=t*t*(3-2*t);
    float x=chart_bound(left+(left<90?55:-55),640*zoom-480);
    float y=north?0:fmaxf(110,top+(top<168?38:-18));
    return (ChallengeView){x+(left-x)*blend,y+(top-y)*blend,zoom,right,north?87:4};
}
