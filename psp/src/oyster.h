#pragma once
/* Windows 40A525..40B750. All anchors are at the center of the 100x100
   frame. The box around a pearl and the biting jaws use different spaces. */
static void hurt(Game *g);
static void eat(Game *g,Fish *f,const Group *a);
static void queue_bite(Game *g,Fish *f);
static void break_school(Game *g,const Fish *f);
static int shell(int k){return k==OYSTER||k==FAST_OYSTER;}
int oyster_open(const Fish *f,const Group *a){
    return shell(a->kind)&&f->shellPhase==OPEN&&!f->cooldown&&f->pearl!=NO_PRIZE;
}
int oyster_frame(const Fish *f){
    switch(f->shellPhase){
    case OPENING:return (12-f->timer)/3;
    case OPEN:return 4;
    /* At 50 fps the first of three closing ticks lands on frame 5.
       Hold open.5.jpg (index 4) instead of wrapping to the closed shell. */
    case CLOSING:return f->timer>=3?4:f->timer*50/HZ;
    default:return 0;
    }
}
static int treasure(Game *g){
    float r=rnd(g);
    if(!g->timed && r<.06f)return EXTRA_LIFE;
    return r<.15f?BLACK_PEARL:PEARL;
}
static int ticks_in_range(Game *g,const float range[2]){
    return (int)ceilf(HZ*between(g,range[0],range[1]));
}
static void oyster_start(Game *g,Fish *f,const Group *a){
    f->shellPhase=CLOSED;f->timer=ticks_in_range(g,a->stateTime);
    if(!a->fixed[f->wave][2])f->pearl=(g->expanded&&g->stage==67)?PEARL:treasure(g);
}
static int overlaps(float dx,float dy,float rx,float ry,const float bounds[4]){
    return dx+rx>bounds[0]&&dy+ry>bounds[1]&&dx-rx<bounds[2]&&dy-ry<bounds[3];
}
static int mouth_over(const Game *g,float x,float y,float rx,float ry){
    float k=scale_of_player(g);
    return overlaps(g->level->halfWidth+(g->player.x-x)*g->player.facing/k,(y-g->player.y)/k,rx/k,ry/k,g->level->hot);
}
static void oyster_update(Game *g,Fish *f,const Group *a){
    if(f->shellPhase==EMPTY_SHELL||--f->timer>0)return;
    int renew=a->fixed[f->wave][2];
    switch(f->shellPhase){
    case CLOSED:
        f->shellPhase=OPENING;f->timer=12;
        if(renew)f->pearl=rnd(g)<.60f?treasure(g):NO_PRIZE;
        break;
    case OPENING:
        f->shellPhase=OPEN;f->timer=ticks_in_range(g,a->moveTime);
        break;
    case OPEN:{
        for(int i=0;i<MAX_FISH;i++){
            Fish *b=&g->fish[i];
            if(!b->active||b==f)continue;
            const Group *species=&g->level->groups[b->group];
            if(species->kind>POISON||species->size<=g->level->size[g->tier])continue;
            if(overlaps(b->pos.x-f->pos.x,b->pos.y-f->pos.y,species->rx*species->scale,
                        species->ry*species->scale,a->hot)){
                f->timer=HZ/2;return;
            }
        }
        sound(g,SND_OYSTER);
        for(int i=0;i<MAX_FISH;i++){
            Fish *b=&g->fish[i];
            if(!b->active||b==f)continue;
            const Group *species=&g->level->groups[b->group];
            if(species->kind>POISON||species->size>g->level->size[g->tier])continue;
            if(overlaps(b->pos.x-f->pos.x,b->pos.y-f->pos.y,species->rx*species->scale,
                        species->ry*species->scale,a->hot)){
                if(species->school)break_school(g,b);
                b->active=0;
            }
        }
        float k=scale_of_player(g);
        if(overlaps(g->player.x+g->player.facing*g->level->bodyX*k-f->pos.x,
                    g->player.y+g->level->bodyY*k-f->pos.y,
                    g->level->rx*k,g->level->ry*k,a->hot)&&!g->dying&&!g->invuln){
            hurt(g);
        }
        f->shellPhase=CLOSING;f->timer=3;
        break;
    }
    case CLOSING:
        if(!renew&&(!f->pearl||f->cooldown))f->shellPhase=EMPTY_SHELL;
        else{f->shellPhase=CLOSED;f->timer=ticks_in_range(g,a->stateTime);}
        break;
    }
}
static void oyster_contact(Game *g,Fish *f,const Group *a){
    if(!oyster_open(f,a))return;
    if(g->expanded&&g->stage==67){
        /* The challenge card asks Orville to lead a predator through each
           pearl. Credit a shell once, only while its jaws are open. */
        for(int i=0;i<MAX_FISH;i++){
            const Fish *b=&g->fish[i];
            if(!b->active||b->dazed)continue;
            const Group *species=&g->level->groups[b->group];
            if((species->kind!=CHASE&&species->kind!=TAIL)||species->size<=g->level->size[g->tier])continue;
            float rx=species->rx*species->scale,ry=species->ry*species->scale;
            float mouth=b->pos.x+b->pos.facing*rx*.55f;
            if(fabsf(mouth-f->pos.x)>rx*.65f+a->rx*a->scale ||
               fabsf(b->pos.y-f->pos.y)>ry+a->ry*a->scale)continue;
            eat(g,f,a);
            return;
        }
        return;
    }
    /* Raw collision (38,50)..(67,83) from upper left, then scale. */
    if(mouth_over(g,f->pos.x+2.5f*a->scale,f->pos.y+16.5f*a->scale,
                  a->rx*a->scale,a->ry*a->scale))queue_bite(g,f);
}
