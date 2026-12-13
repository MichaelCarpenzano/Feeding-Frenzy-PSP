#pragma once

/* Pausing does not advance the simulation. Hold the displayed fraction of
   the last tick across the pause popup and its controller guide, then let
   interpolation catch up without replaying any part of the movement. */
static struct {
    const Game *owner;
    int stage,tick,held;
    Scene scene;
    float phase;
} water_view;

static Scene water_scene(const Game *g){
    return g->scene==PAUSE?g->pausedFrom:g->scene;
}
static float display_phase(const Game *g,float f){
    if(g->scene==CONTROLS && g->returnScene==PAUSE)return f;
    Scene scene=water_scene(g);
    int pause=g->scene==PAUSE;
    if(!pause && scene!=PLAY && scene!=FLEE && scene!=MERMAID && scene!=CLEARING){
        water_view.owner=NULL;
        return f;
    }
    int same=water_view.owner==g && water_view.stage==g->stage &&
             water_view.tick==g->ticks && water_view.scene==scene;
    if(pause)f=same?water_view.phase:1.f;
    else if(same && water_view.held)f=fmaxf(f,water_view.phase);
    water_view.held=pause || (same && water_view.held);
    water_view.owner=g;water_view.stage=g->stage;water_view.tick=g->ticks;
    water_view.scene=scene;water_view.phase=f;
    return f;
}

/* The next briefing and results both start on the same Deluxe reef.
   Blend to it in the outgoing scene's last four ticks (133 ms). */
static void stage_backdrop(float remaining){
    if(remaining>=4)return;
    float t=1-fmaxf(0,remaining)*.25f;
    unsigned color=RGBA(255,255,255,(int)(255*t*t*(3-2*t)));
    Frame r=ART_PLAIN_BG;
    for(int x=0;x<r.w;x+=32){
        int w=r.w-x<32?r.w-x:32;
        quad(r.page,r.x+x,r.y,w,r.h,x,0,w,r.h,color);
    }
}
