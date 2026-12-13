#pragma once

/* Classic reserves the top strip. The Xbox overlay exposes 24 more pixels
   above and below the same simulation camera, clamped at the reef edges. */
static int water_inset(const Game *g){return modern_hud(g)?0:HUD_H;}
static float water_top(const Game *g,float f){
    float y=.6f*lerp(g->oldcam,g->camera,f);
    if(!modern_hud(g))return HUD_H-y;
    return fminf(0,fmaxf(272-.6f*g->level->height,HUD_H*.5f-y));
}

/* Included after the GE drawing helpers in render.c. Positions here are display
   pixels. Frame dimensions and offsets already include the 0.6 world scale. */
static void draw_animation(const Animation *a,int frame,float x,float y,float scale,int dir,unsigned color){
    dir=dir<0?-1:1;
    image(a->frames[frame%a->count],x-a->dx*scale*dir,y-a->dy*scale,scale,dir,color);
}
#include "fish_anim.h"
static void draw_sprite(int sprite,int frame,float x,float y,float scale,int dir,unsigned color){
    draw_animation(&ART_SPRITES[sprite],frame,x,y,scale,dir,color);
}

static void ocean_tile(int page,float x,float y,int width,int height,int border){
    if(y>=272||y+height<=0||x>=480||x+width<=0)return;
    /* Narrow vertical strips keep GE texture fetches local. The four Big Ridge
       pages each have one real neighboring texel outside their visible edges. */
    for(int u=0;u<width;u+=32){
        if(x+u>=480)break;
        if(x+u+32>0)quad(page,border+u,border,32,height,x+u,y,32,height,WHITE);
    }
}

static unsigned fish_color(const Group *a,int skin,int frozen){
    if(frozen&&a->kind<=PUFFER)return RGBA(144,223,255,255);
    if(skin)return WHITE; /* Template HSV offsets are baked into the frames. */
    if(a->kind==GOLDEN)return RGBA(255,218,57,255);
    if(a->kind==POISON)return RGBA(69,255,92,255);
    if(a->kind==BOSS)return RGBA(255,171,151,255);
    return WHITE;
}

static void ocean_shell(const Fish *fish,const Group *group,float x,float y){
    int frame=oyster_frame(fish);
    float scale=group->scale;
    draw_sprite(SPR_OYSTER,frame,x,y,scale,1,WHITE);
    if(fish->pearl&&frame){
        int sprite=fish->pearl==BLACK_PEARL?SPR_BLACK_PEARL:fish->pearl==EXTRA_LIFE?SPR_LIFE:SPR_PEARL;
        int closing=fish->shellPhase==CLOSING;
        float prize=(closing?.8f:.9f)*frame/5.f;
        if(closing&&prize<.3f)return;
        float k=scale*prize;
        draw_sprite(sprite,0,x,y+9*scale,k*(sprite==SPR_LIFE?1.25f:1.f),1,WHITE);
        for(int i=0;i<6;i++){
            float a=(fish->age+i*13)*.18f;
            float pulse=sinf((fish->age+i*4)*.26f);
            if(pulse>0)image(ART_SPARKLE[i%4],x+14*k*cosf(a),y+9*scale+11*k*sinf(a),
                             .24f*pulse,1,WHITE);
        }
    }
}

static void ocean_fish(const Game *g,float f,float left,float top){
    /* Group order keeps actors with the same texture together. */
    for(int k=0;k<g->level->count;k++){
        const Group *group=&g->level->groups[k];
        int skin=g->expanded?0:ART_SKIN[g->stage-1][k];
        unsigned color=fish_color(group,skin,g->frozen);
        float scale=group->scale/ART_VARIANTS[skin].scale;
        for(int i=0;i<MAX_FISH;i++){
            const Fish *a=&g->fish[i];
            if(!a->active||a->group!=k)continue;
            const Body *p=&a->pos;
            float x=left+.6f*lerp(p->oldx,p->x,f);
            float y=top+.6f*lerp(p->oldy,p->y,f);
            if(x < -200||x>680||y < -120||y>392)continue;
            int kind=group->kind,sprite=group->sprite,dir=a->swimFacing?a->swimFacing:p->facing;
            int frame=a->age/2+i;
            if(kind==OYSTER||kind==FAST_OYSTER){
                ocean_shell(a,group,x,y);
                continue;
            }
            if(kind==MINE&&a->cooldown>0){
                int elapsed=12-a->cooldown;
                if(elapsed>=0)draw_sprite(SPR_EXPLODE,elapsed*5/12,x,y,1.2f+.035f*elapsed,1,WHITE);
                continue;
            }
            if(kind==PUFFER&&a->inflated){
                sprite=SPR_PUFF;
                int age=42-a->inflated;
                frame=age<4?age:(a->inflated<4?a->inflated-1:3+(a->age/3)%3);
            }
            if(g->timed&&!g->level->bonus&&sprite==SPR_STAR)sprite=SPR_TIME;
            if(kind==POWERUP||kind==MINE)dir=1; /* Keep lettering readable. */
            unsigned tint=a->dazed?RGBA(144,223,255,255):a->tail>53?CORAL:color;
            int idle=!g->frozen&&!a->dazed&&p->vx*p->vx+p->vy*p->vy<=10.f;
            if(!(sprite!=SPR_PUFF && dc_swim(g,k,2*frame,a->turn,idle,0,x,y,group->scale,dir,tint)) &&
               !draw_fish_action(sprite,skin,a->turn,idle,a->age,x,y,group->scale,dir,tint))
                draw_animation(art_skin_animation(skin,sprite),frame,x,y,scale,dir,tint);
            if(kind==GOLDEN){
                int px=(int)(x+dir*((a->age+i)%18-9)),py=(int)y-4;
                image(ART_SPARKLE[i%4],px,py,.35f,1,WHITE);
            }else if(kind==POISON){
                image(ART_BUBBLE,x-dir*12,y-2-(a->age%9),.35f,1,RGBA(105,255,91,208));
            }
        }
    }
}

static void ocean_bonus(const Game *g,float f,float left,float top){
    const Body *m=&g->mermaid;
    if(g->mermaidActive){
        float x=left+.6f*lerp(m->oldx,m->x,f),y=top+.6f*m->y;
        draw_sprite(SPR_MERMAID,g->mermaidTime/2,x,y,g->level->mermaidScale,m->facing,WHITE);
        for(int i=0;i<16;i++){
            float t=fmodf(i*7+g->mermaidTime+f,30.f);
            image(ART_SPARKLE[i%4],x-m->facing*(14+2.7f*t),
                  y+17*sinf(i*5+.1f*t),.23f+.25f*sinf(t*.1047f),1,
                  RGBA(255,255,255,(int)(255-8*t)));
        }
    }
    for(int i=0;i<MAX_STARS;i++){
        const Body *d=&g->drop[i];
        if(!d->facing)continue;
        draw_sprite(SPR_STAR,0,left+.6f*lerp(d->oldx,d->x,f),top+.6f*lerp(d->oldy,d->y,f),
                    g->level->starScale*fminf(1,fmaxf(.1f,g->dropAge[i]/18.f)),1,WHITE);
    }
}
static void ocean_player(const Game *g,float f,float left,float top){
    const Body *p=&g->player;
    float t=g->ticks+f;
    int sprite=g->level->sprite,dir=p->facing<0?-1:1;
    const Frame r=ART_SPRITES[sprite].frames[0];
    float scale=scale_of_player(g);
    /* A timeout ends the tick before move_player updates the old pose. */
    float pose=water_scene(g)==CLEARING&&!g->timeLeft&&(g->timed||g->level->bonus)?1.f:f;
    float x=left+.6f*lerp(p->oldx,p->x,pose),y=top+.6f*lerp(p->oldy,p->y,pose);
    float w=r.w*scale,h=r.h*scale;
    if(g->dash||g->boost){
        /* Aim the wake along the actual velocity, including vertical dashes. */
        float vx=p->vx*.014f,vy=p->vy*.014f;
        for(int i=1;i<=5;i++){
            float wave=(i&1)?2.f:-2.f;
            image(ART_BUBBLE,x-w*.31f*dir-i*vx,y-i*vy+wave,.55f-i*.057f,1,
                  RGBA(202,250,255,212-23*i));
        }
    }
    if(g->special&&ability_kind(g)==DC_STING){
        for(int i=0;i<6;i++){
            float sweep=fmodf(i*.167f+t*.047f,1);
            image(ART_SPARKLE[i%4],x+(i-2.5f)*7,y-h*.2f-sweep*68,.5f,1,GOLD);
        }
    }else if(g->special&&ability_kind(g)!=DC_INFLATE){
        /* Two converging streams narrow toward the mouth. */
        for(int i=0;i<12;i++){
            float u=1.f-fmodf(t+i*3.25f,20.f)*.05f;
            float side=(i&1)?1.f:-1.f;
            float px=x+dir*(w*.34f+u*80.f);
            float py=y+h*.09f+side*u*(15+4*(i%5));
            image(ART_BUBBLE,px,py,.18f+u*.48f,1,RGBA(210,253,255,205));
        }
    }
    unsigned tint=g->confused?RGBA(146,255,125,255):(g->fury?RGBA(255,182,132,255):WHITE);
    if(g->invuln&&!g->entering&&!g->shield&&(g->invuln/3)%2)tint=(tint&0x00ffffffu)|0x99000000u;
    int resting=!g->entering&&!g->dash&&p->vx*p->vx+p->vy*p->vy<=10.f;
    if(dc_swim(g,-1,g->dash?2*g->ticks:g->ticks,g->turn,resting,g->bite,x,y,scale,dir,tint)){
        /* The expansion poses include the bite and idle loops. */
    }else if(g->bite&&ART_BITE[sprite].count){
        const Animation *a=&ART_BITE[sprite];
        int frame=(12-g->bite)/2;
        image(a->frames[frame],x-a->dx*scale*dir,y-a->dy*scale,scale,dir,tint);
    }else if(!draw_fish_action(sprite,0,g->turn,!g->entering&&!g->dash&&p->vx*p->vx+p->vy*p->vy<=10.f,
                               g->ticks,x,y,scale,dir,tint))
        draw_sprite(sprite,g->dash?g->ticks:g->ticks/2,x,y,scale,dir,tint);
    if(g->shield){
        float halo=(w>h?w:h)/13.f+.12f*sinf(t*.18f);
        image(ART_BUBBLE,x,y,halo,1,RGBA(195,255,255,90));
    }
    if(g->stun||g->confused)
        image(ART_STUN_STARS[(g->ticks/2)%10],x,y-h*.42f,.5f,1,WHITE);
}

/* Reconstruct the 30 Hz motion at display time. With no external force the
   velocity keeps its direction. 44E020 slows it before each move and stops
   at zero, so it never turns around and falls back onto the fish. */
static void ocean_chomps(const Game *g,float f,float left,float top){
    unsigned count=g->chompCount<CHOMPS?g->chompCount:CHOMPS;
    for(unsigned i=count;i;i--){
        const Chomp *c=&g->chomps[(g->chompCount-i)%CHOMPS];
        const ChompMotion *fx=&ART_CHOMP_FX[c->frame];
        float age=(g->ticks-c->tick)+f;
        float t=age/(fx->life*HZ);
        if(t>=1)continue;
        float vx=lerp(fx->vx0,fx->vx1,c->drift),vy=fx->vy;
        float step=fx->accel/(HZ*sqrtf(vx*vx+vy*vy));
        float speed=1.f,travel=0;
        for(float ticks=age;ticks>0;ticks-=1){
            speed+=step;
            if(speed<=0)break;
            travel+=speed*fminf(1.f,ticks);
        }
        float u=fminf(1,fmaxf(0,(t-fx->t0)/(fx->t1-fx->t0)));
        float scale=lerp(fx->scale0,fx->scale1,u);
        int alpha=(int)(255*fminf(1,lerp(fx->alpha0,fx->alpha1,t)));
        Frame r=ART_CHOMP[c->frame];
        float x=left+.6f*(c->x+vx*travel/HZ);
        float y=top+.6f*(c->y+vy*travel/HZ);
        /* Keep lettering inside the shorter PSP playfield at its edges. */
        float hw=r.w*scale*.5f,hh=r.h*scale*.5f;
        x=fmaxf(hw,fminf(480-hw,x));
        y=fmaxf(water_inset(g)+hh,fminf(272-hh,y));
        image(r,x,y,scale,1,RGBA(255,255,255,alpha));
    }
}

static void reef_layer(int bg,float left,float top,float t,int foreground){
    for(int i=0;i<12;i++){
        const Prop *p=&copy.scenery[bg][i];
        float x=left+p->x,y=top+p->y;
        if(!p->id)break;
        if(!foreground&&p->id==-1&&x>=-30&&x<510){
            /* bubbleStreamNarrow.xml, three emissions per second. */
            for(int j=0;j<20;j++){
                float age=fmodf(t+10*j,200.f)/HZ;
                float py=y-.6f*(age*(20+(j*23)%60)+age*age*6.4f);
                image(ART_BUBBLE,x+age*((j%5)-2)+2*sinf(age*5+j),py,
                      .18f+age*.021f,1,RGBA(255,255,255,51+(int)(age*4)));
            }
        }else if(foreground&&p->id>0&&(unsigned)p->id<=sizeof ART_REEF/sizeof *ART_REEF){
            Frame r=ART_REEF[p->id-1];
            quad(r.page,r.x+(p->sx<0?r.w:0),r.y+(p->sy<0?r.h:0),
                 p->sx<0?-r.w:r.w,p->sy<0?-r.h:r.h,x,y,r.w*fabsf(p->sx),r.h*fabsf(p->sy),WHITE);
        }
    }
}
static void ocean_scenery(int bg,float left,float top,float t,int foreground){
    if(foreground){reef_layer(bg,left,top,t,1);return;}
    if(bg==BG_RIDGE){
        for(int n=0;n<4;n++)ocean_tile(bg+n,left+384*(n%2),top+288*(n/2),384,288,1);
    }else ocean_tile(bg,left,top,480,360,0);
    reef_layer(bg,left,top,t,0);
    for(int i=0;i<21;i++){
        float py=290-fmodf(i*53+t*(.42f+(i%4)*.13f)-top*.35f+128,310.f);
        float px=fmodf(i*83+left*.35f+550,510.f)-15+5*sinf(t*.034f+i);
        image(ART_BUBBLE,px,py,.18f+.11f*(i%4),1,RGBA(240,255,255,140));
    }
}
static void ocean(const Game *g,float f){
    /* GU takes width and height. Keep row 272 clear of the display buffer. */
    int inset=water_inset(g);
    sceGuScissor(0,inset,480,272-inset);
    float left=-.6f*lerp(g->oldX,g->camX,f);
    float top=water_top(g,f);
    int bg=g->level->background;
    float t=g->ticks+f;
    int dc=g->expanded&&dc_art_stage==g->stage;
    if(dc)dc_scenery(g,left,top,t);
    else ocean_scenery(bg,left,top,t,0);
    /* Fish simulation stops at timeout. Do not replay the last half-step
       on every other frame of the four-second result cue. */
    ocean_fish(g,water_scene(g)==CLEARING?1.f:f,left,top);
    if(g->mermaidTime||g->mermaidActive)ocean_bonus(g,f,left,top);
    if(!g->dying)ocean_player(g,f,left,top);
    else{
        float age=44-g->dying+f;
        for(int i=0;i<8;i++){
            float x=left+.6f*g->player.x+(i-3.5f)*(.9f+age*.21f);
            float y=top+.6f*g->player.y-age*(1.4f+(i%3)*.7f);
            image(ART_BUBBLE,x,y,.24f+.14f*(i%4),1,RGBA(212,249,255,5*g->dying));
        }
    }
    if(!dc)ocean_scenery(bg,left,top,t,1);
    ocean_chomps(g,f,left,top);
    sceGuScissor(0,0,480,272);
}
