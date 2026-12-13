#pragma once
#include "sound.h"

/* Deluxe config/splats.xml. Growth starts where the player was when the
   size changed. Both streaks start at (320,240) in screen space (43A890).
   The SF Fedora atlas contains capitals only. */
static void reward_effects(const Game *g,float fraction){
    float now=g->ticks+1+(g->scene==PAUSE?water_view.phase:fraction);
    float up=(now-g->levelUpTick)/HZ,chain=(now-g->frenzyTick)/HZ;
    if(g->levelUpTick && up>=0 && up<1){
        float x=fminf(403,fmaxf(77,g->levelUpX*.6f));
        int inset=water_inset(g);
        float y=water_top(g,1)+.6f*g->camera+g->levelUpY*.6f;
        sceGuScissor(0,inset,480,272-inset);
        if(up<.4f){
            float t=up/.4f;
            image(ART_LEVEL_BURST,x,y-60*up,.5f+t,1,RGBA(255,255,255,(int)(255*(1-t))));
        }
        float scale=CLASSIC_SCALE*(.5f+up);
        classic_frenzy(x,fmaxf(inset+2,y-120*up-24*scale),1,scale,
                       RGBA(10,217,0,(int)(255*(1-up))),"LEVEL UP!");
        sceGuScissor(0,0,480,272);
    }
    if(g->frenzyTick && chain>=0 && chain<.8f){
        float t=chain/.8f,scale=CLASSIC_SCALE*(.5f+t);
        int a=(int)(255*(1-t)),twice=g->frenzyMult==3;
        classic_frenzy(240,classic_y(240-100*chain)-24*scale,1,scale,
                       twice?RGBA(255,26,9,a):RGBA(10,217,0,a),
                       twice?"DOUBLE FRENZY!":"FEEDING FRENZY!");
    }
}

/* gamewon.xml and fx/fireworks.xml. A seed per emission keeps the effect
   independent of frame rate, other menus and the next game's spawn rolls. */
static float spark_roll(unsigned *state){
    *state=*state*214013u+2531011u;
    return ((*state>>16)&32767)/32768.f;
}
static void fireworks(float ticks){
    float now=ticks/HZ;
    if(now<0 || now>=8)return;
    for(int i=(int)fmaxf(0,40*(now-3));i<200 && i<=40*now;i++){
        unsigned seed=0x9e3779b9u*(i+1);
        float age=now-i/40.f,life=.75f+2.25f*spark_roll(&seed);
        if(age>=life)continue;
        float x=140+360*spark_roll(&seed),y=105+20*spark_roll(&seed);
        float vx=-10+20*spark_roll(&seed),vy=-150+130*spark_roll(&seed);
        /* Decelerate along the current heading, then apply gravity. */
        for(float left=age;left>0;left-=1.f/HZ){
            float dt=fminf(left,1.f/HZ);
            float drag=fmaxf(0,1-60*dt/sqrtf(vx*vx+vy*vy+.0001f));
            vx*=drag;
            vy=vy*drag+120*dt;
            x+=vx*dt;y+=vy*dt;
        }
        float start=.6f+.4f*spark_roll(&seed),end=.4f*spark_roll(&seed);
        float t=age/life;
        image(ART_SPARKLE[(int)(4*spark_roll(&seed))],classic_x(x),classic_y(y),
              lerp(start,end,t)*CLASSIC_SCALE,1,RGBA(255,255,255,(int)(255*(.7f+.3f*t))));
    }
}

/* Reconstruct the counters from the menu clock. The score, bank and
   unlocks are already committed, so leaving early never loses a reward. */
typedef struct {
    int count[5],columns,bank,clock,percent,seconds,bonus,score,rank,fact,cue;
} ResultTally;

/* 429EF0 increments by a power of ten, shrinking the step as the gap
   closes. Intervals of .05 s and .03 s take two and one 30 Hz ticks. */
static int tally_transfer(int *ticks,int total,int period,int limit,int *cue){
    int moved=0;
    while(moved<total && *ticks>=period){
        int step=1;
        while(step<limit && total-moved>10*step)step*=10;
        moved+=step;
        *ticks-=period;
        if(!*ticks)*cue=SND_HOVER;
    }
    return moved;
}

enum { TALLY_START=18, TALLY_GAP=15 };
static ResultTally result_tally(const Game *g){
    ResultTally r={.bank=g->foodBank,.clock=-1,.cue=-1,.fact=-1};
    int ticks=g->menuTicks;
    int credit=g->foodCaught<g->foodBank?g->foodCaught:g->foodBank;
    if(!g->timed)r.bank-=credit;
    if(g->level->bonus){
        /* 428535, 4291B0 and 428C70: percentage, convert time into
           points, then roll those points into the total score. */
        int target=100*g->caught/g->level->goal;
        r.seconds=(g->timeLeft-g->banked+HZ-1)/HZ;
        r.score=g->score-g->bonusPoints;
        r.clock=g->banked;
        ticks-=24;
        r.percent=tally_transfer(&ticks,target,2,1000,&r.cue);
        if(ticks<0 || r.percent<target)return r;
        if(!ticks)r.cue=g->bonusPoints?SND_STAR:SND_EATEN;
        if(g->bonusPoints){
            ticks-=24;
            int elapsed=tally_transfer(&ticks,r.seconds,2,1,&r.cue);
            r.bonus=elapsed==r.seconds?g->bonusPoints:elapsed*50;
            r.seconds-=elapsed;
            if(r.seconds)return r;
            ticks-=24;
            int points=tally_transfer(&ticks,r.bonus,2,100,&r.cue);
            r.bonus-=points;r.score+=points;
            if(r.bonus)return r;
        }
        ticks-=18;
        if(g->timed){
            int extra=g->timeLeft-g->banked;
            int seconds=tally_transfer(&ticks,(extra+HZ-1)/HZ,2,1000,&r.cue);
            r.clock+=seconds*HZ<extra?seconds*HZ:extra;
        }else r.bank+=tally_transfer(&ticks,credit,1,1,&r.cue);
        return r;
    }

    /* 429528: reveal each populated column and the final star/time
       counter. 428DC0 then empties each column into the normal Food Bank. */
    const signed char *order=prey_order(g);
    while(r.columns<4 && order[r.columns]>=0)r.columns++;
    ticks-=TALLY_START;
    int original[5];
    for(int col=0;col<=r.columns;col++){
        original[col]=col==r.columns?g->stars:portrait_count(g,order[col]);
        r.count[col]=ticks<0?-1:original[col];
        if(!ticks)r.cue=SND_BITE;
        if(col<r.columns)ticks-=TALLY_GAP;
    }
    ticks-=18;
    if(ticks<0)return r;
    if(g->timed){
        r.clock=g->timeLeft;
        if(!ticks)r.cue=SND_STAR;
    }else{
        for(int col=0;col<=r.columns;col++){
            int moved=tally_transfer(&ticks,original[col],2,1000,&r.cue);
            r.count[col]-=moved;
            r.bank+=moved<credit?moved:credit;
            credit-=moved<credit?moved:credit;
            if(r.count[col])return r;
        }
        /* Include pickups without a portrait. Restore the catch totals
           after the transfer so they remain readable on PSP. */
        r.bank=g->foodBank;
        for(int col=0;col<=r.columns;col++)r.count[col]=original[col];
        if(!ticks)r.cue=SND_STAR;
        ticks-=18;
        if(ticks<0)return r;
        r.rank=1;
        if(!ticks)r.cue=SND_BITE;
    }
    r.fact=ticks-23;
    if(!r.fact)r.cue=SND_SPAWN;
    return r;
}

int results_sound(const Game *g){return result_tally(g).cue;}

/* 429601 and chompSplatLevelEnd in eatSplats.xml reuse Small1. Give each
   slot a stable sideways velocity without consuming a gameplay roll. */
static float tally_x(int columns,int slot){
    /* Reserve one column for the star or timer. Fewer species leave no holes. */
    return 240+(slot-.5f*columns)*fminf(65,200.f/(columns?columns:1));
}
static void tally_chomp(int elapsed,float x){
    if(elapsed<0 || elapsed>=.42f*HZ)return;
    float t=elapsed/(.42f*HZ),vx=(((int)x*73+29)%161)-80;
    float slowdown=600.f/(HZ*sqrtf(vx*vx+220.f*220.f)),travel=0;
    for(int i=1;i<=elapsed;i++)travel+=fmaxf(0,1-i*slowdown)/HZ;
    float scale=.1f+.5f*fminf(1,t/.35f);
    image(ART_CHOMP[3],x+classic_y(vx*travel),101-classic_y(220*travel),
          scale*CLASSIC_SCALE/.6f,1,RGBA(255,255,255,(int)(255*fminf(1,2-2*t))));
}
