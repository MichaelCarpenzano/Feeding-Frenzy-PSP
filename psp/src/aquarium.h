#pragma once

/* The screensaver has its own clock. One deterministic choice per crossing
   keeps direction and depth stable at 30 Hz and interpolated display rates. */
static void aquarium_swim(const AquariumGroup *a,const AquariumWave *w,
                          unsigned seed,float age){
    const Animation *anim=art_skin_animation(a->skin,a->sprite);
    const float zoom=272.f/480.f;
    float scale=a->scale*zoom/.6f/ART_VARIANTS[a->skin].scale;
    float hw=(anim->frames[0].w*.5f+fabsf((float)anim->dx))*scale;
    float hh=(anim->frames[0].h*.5f+fabsf((float)anim->dy))*scale;
    seed^=seed>>16;
    seed*=0x7feb352du;
    seed^=seed>>15;
    float lane=((seed>>8)&65535)/65535.f,phase=(seed&255)*.02454f;
    int dir=seed>>31?1:-1;
    float u=age/w->duration;
    if(a->edge){
        /* Jellyfish float from below. Mines drift down from the surface. */
        float y=136+a->edge*(u-.5f)*(272+2*hh+12);
        float x=lerp(42,438,lane)+a->drift*zoom*age/HZ*.35f+6*sinf(age*.049f+phase);
        draw_animation(anim,(int)(age/2)+((seed>>24)&15),x,y,scale,1,WHITE);
        return;
    }
    float gap=a->spacing*zoom;
    float span=480+2*hw+14+(w->count-1)*gap;
    float x=240+dir*(span*u-240-hw-7);
    float bend=age*.034f+phase;
    float swing=fminf(a->drift*zoom*.62f,28.f);
    float margin=fminf(115.f,hh+gap+swing+10);
    float y=lerp(margin,272-margin,lane)+swing*sinf(bend);
    for(int j=0;j<w->count;++j){
        float px=x-dir*j*gap;
        float py=y;
        if(w->count>1){
            px+=2.5f*sinf(age*.061f+j*2.1f);
            py+=((j%3)-1)*gap+3.5f*sinf(bend-j*1.7f);
        }
        int frame=(int)(age/2)+((seed>>24)&15)+j*3;
        draw_animation(anim,frame,px,py,scale,dir,WHITE);
    }
}

static void aquarium_screen(const Game *g,float f){
    int bg=g->page;
    if((unsigned)bg>=BG_COUNT)return;
    float t=g->menuTicks+f;
    float left=0,top=-56-29*sinf(.0038f*t);
    if(bg==BG_RIDGE){
        left=-144-136*sinf(.0032f*t);
        top=-150-128*sinf(.0023f*t);
    }
    ocean_scenery(bg,left,top,t,0);
    /* Enter an already populated tank. Evaluate intervals modulo each
       group's own period, including any crossing begun in the prior cycle. */
    static const unsigned short opening[BG_COUNT]={221,481,346,309,330,317};
    unsigned clock=(unsigned)g->menuTicks+opening[bg];
    for(int i=ART_AQUARIUM_OFFSET[bg];i<ART_AQUARIUM_OFFSET[bg+1];++i){
        const AquariumGroup *a=&ART_AQUARIUM[i];
        for(int j=0;j<12;++j){
            const AquariumWave *w=&a->waves[j];
            unsigned elapsed=clock+a->period-w->start;
            unsigned age=elapsed%a->period;
            if(age>=w->duration)continue;
            unsigned seed=(i+1)*0x9e3779b9u+j*0x85ebca6bu+elapsed/a->period;
            aquarium_swim(a,w,seed,age+f);
        }
    }
    ocean_scenery(bg,left,top,t,1);
}
