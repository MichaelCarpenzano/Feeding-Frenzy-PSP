#include "game.h"
#include "fish_anim.h"
#include "achievements.h"
#include "sound.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static float minimum(float a,float b){return a<b?a:b;}
static float clamp(float v,float lo,float hi){return v<lo?lo:(v>hi?hi:v);}
static float random_unit(unsigned *seed){
    *seed=*seed*214013u+2531011u;
    return (float)((*seed>>16)&32767)/32768.0f;
}
static float rnd(Game *g){return random_unit(&g->seed);}
static float between(Game *g,float a,float b){return a+rnd(g)*(b-a);}
static void sound(Game *g,int effect){g->sounds|=1u<<effect;}
static void banner(Game *g,const char *msg){g->notice=msg;g->noticeTicks=38;}
static void count_down(int *v){if(*v>0)--*v;}
float scale_of_player(const Game *g){
    const float *scale=g->level->scale;
    float s=scale[g->tier];
    /* Deluxe 411180: the player pops to full size and settles over six ticks.
       The first visible step is simultaneous with the new food threshold. */
    if(g->tier && g->grow){
        float old=scale[g->tier-1];
        float t=1-g->grow/6.f;
        s=old+(s-old)*(t>0?.293f+sinf(2.356f*t):0);
    }
    return s;
}

Pad pad_decode(int lx,int ly,int right,int down,unsigned press){
    float x=(lx-128)/(lx<128?128.f:127.f), y=(ly-128)/(ly<128?128.f:127.f);
    if(right||down){x=(float)right;y=(float)down;}
    float len=sqrtf(x*x+y*y);
    if(len<=0.16f)return (Pad){0,0,press};
    float factor=(minimum(len,1)-0.16f)/(0.84f*len);
    return (Pad){x*factor,y*factor,press};
}
static Body body(float x,float y,int dir){return (Body){x,y,x,y,0,0,dir};}

static void start_tips(Game *g){
    g->tipTicks=0;g->tipSeen=0;
    for(int i=0;i<g->level->count;i++)if(g->taken[i])g->tipSeen|=UINT64_C(1)<<i;
}
static void respawn(Game *g){
    g->turn=g->levelUpTick=g->frenzyTick=0;
    const Stage *s=g->level;
    if(stage_mode(g)==DC_SURVIVAL)g->timeLeft=s->seconds*HZ;
    g->player=body(s->width*.5f,s->height*.5f,1);
    g->oldcam=g->camera=(s->height-VIEW_H)/2.f;
    g->oldX=g->camX=(s->width-WIDTH)/2.f;
    g->invuln=HZ*3;start_tips(g);
    g->stun=g->confused=g->special=g->dash=g->wait=g->dying=0;
    g->charge=MAX_CHARGE;
}
#include "oyster.h"
/* First player size that can eat this species. Never use the order of XML
   spawn groups as a size rank. Some stages unlock two species at once. */
int prey_tier(const Stage *s,const Group *a){
    if(a->kind==BOSS)return 2;
    if(a->kind==TAIL||a->kind>=POISON)return 3;
    for(int i=0;i<3;i++)if(a->size<s->size[i])return i;
    return 3;
}
int can_eat_group(const Game *g,const Group *a){
    return prey_tier(g->level,a)<=g->tier;
}
int edible(const Game *g,const Fish *f){
    const Group *a=&g->level->groups[f->group];
    if(a->kind==POWERUP)return 1;
    if(shell(a->kind))return oyster_open(f,a);
    /* Fury still asks the target if it can be eaten (410FF0, 401AB0).
       A stunned or frozen puffer must first deflate (40CDA0). */
    return !f->inflated && can_eat_group(g,a);
}

static int delay(Game *g,const Group *a){
    int i=g->tier;
    return (int)between(g,a->delayMin[i],a->delayMax[i]+1);
}

/* Each school arrives as a batch. The leader's path supplies the common drift,
   and a wave ID distinguishes its clear bonus from later schools. */
static void spawn_wave(Game *g,int n,int amount){
    const Stage *s=g->level;
    const Group *a=&s->groups[n];
    int dir=rnd(g)<.5f?1:-1;
    float ox=(a->halfWidth>0?a->halfWidth:a->rx)*a->scale;
    float oy=(a->halfHeight>0?a->halfHeight:a->ry)*a->scale;
    float row=between(g,oy,s->height-oy),phase=rnd(g)*6.28318f;
    if(a->kind==TAIL||a->kind==BOSS)
        row=clamp(g->player.y+between(g,-120,120),80,s->height-80);
    float speed=between(g,a->slow,a->fast);
    int wave=++g->waves[n],slot=0;
    if(a->school && amount<2)wave=-wave;
    for(int j=0;j<amount;j++){
        while(slot<MAX_FISH && g->fish[slot].active)++slot;
        if(slot==MAX_FISH)return;
        Fish *f=&g->fish[slot++];
        float x=dir>0?-ox: s->width+ox;
        float y=row;
        if(a->school){
            x-=dir*j*26;
            y+=((j%3)-1)*28;
        }
        if(a->edge!=SIDE){
            x=between(g,32,s->width-32);
            y=a->edge==BOTTOM?s->height+oy:-oy;
            speed=between(g,a->speedY*.66f,a->speedY);
        }
        *f=(Fish){.pos=body(x,y,dir),.active=1,.group=n,.cruise=speed,.drift=phase,.wave=wave};
        if(a->edge==SIDE)f->pos.vx=dir*speed;
        else f->pos.vy=a->edge==BOTTOM?-speed:speed;
    }
}

/* 4.0 deactivates BonusBubbleFreeLife at spawn in Time Attack (418270).
   This includes the fixed ticket at (400,100) in stage 18. Some real
   prey share the fallback sprite, so check the pickup class too. */
static int hidden_life(const Game *g,const Group *a){
    return g->expanded&&g->timed&&a->kind==POWERUP&&a->sprite==SPR_LIFE;
}
static void populate(Game *g){
    const Stage *s=g->level;
    for(int i=0;i<s->count;i++){
        const Group *a=&s->groups[i];
        if(hidden_life(g,a))continue;
        if(shell(a->kind)||(g->expanded&&a->fixed[0][0])){
            for(int j=0;j<PLACEMENTS && a->fixed[j][0];j++){
                for(int k=0;k<MAX_FISH;k++)if(!g->fish[k].active){
                    g->fish[k]=(Fish){.pos=body(a->fixed[j][0],a->fixed[j][1],1),
                        .group=i,.active=1,.wave=j};
                    if(shell(a->kind))oyster_start(g,&g->fish[k],a);
                    else g->fish[k].wave=-j-1;
                    break;
                }
            }
        }else{
            /* Windows starts the offstage spawners empty, including level 1. */
            g->spawn[i]=delay(g,a);
        }
    }
}

static void begin_stage(Game *g,int number,int carry){
    const Stage *s=stage_at(number);
    unsigned seed=g->seed,first=g->unlocked[0],second=g->unlocked[1];
    int timed=g->timed,sensitivity=g->sensitivity,hideHelp=g->hideHelp;
    int music=g->muteMusic,effects=g->muteEffects;
    int modernHud=g->modernHud,hudAvailable=g->hudAvailable;
    int nextLife=carry?g->nextLife:6000,continues=carry?g->continues:2;
    int foodBank=g->foodBank;
    int language=g->language,languages=g->languages,languageChosen=g->languageChosen,creditPages=g->creditPages;
    int directorsCutInstalled=g->directorsCutInstalled;
    int expanded=g->expanded;
    Profile *other=g->otherProfile;
    unsigned firstOther=g->otherUnlocked[0],secondOther=g->otherUnlocked[1];
    Profile *profile=g->profile;
    Awards awards=g->awards;
    int score=carry?g->score:0,lives=carry?g->lives:3;
    int extra=carry&&timed?g->timeLeft:0;
    memset(g,0,sizeof *g);
    g->level=s;g->stage=g->selected=number;g->timed=timed;
    g->language=language;g->languages=languages;g->languageChosen=languageChosen;g->creditPages=creditPages;
    g->directorsCutInstalled=directorsCutInstalled;
    g->expanded=expanded;g->otherProfile=other;
    g->otherUnlocked[0]=firstOther;g->otherUnlocked[1]=secondOther;
    g->awards=awards;
    g->nextLife=nextLife;g->continues=continues;g->foodBank=foodBank;g->profile=profile;
    g->sensitivity=sensitivity;g->hideHelp=hideHelp;g->muteMusic=music;g->muteEffects=effects;
    g->modernHud=modernHud;g->hudAvailable=hudAvailable;
    g->seed=seed;g->scene=PLAY;g->lives=lives;g->score=score;g->mult=1;
    /* Cosmetic rolls must never advance the spawn, treasure or reward stream. */
    g->chompSeed=seed^0x43484f4du;
    g->unlocked[0]=first;g->unlocked[1]=second;
    /* The very long "time" fields on Ticket Frenzy are placeholders.
       The player keeps their Time Attack balance until the round ends. */
    int mode=stage_mode(g);
    int ownClock=s->bonus||mode==DC_SURVIVAL||mode==DC_TICKETS;
    g->timeLeft=mode==DC_TICKETS?0:(ownClock?0:extra)+s->seconds*HZ;
    g->banked=ownClock?extra:0;
    respawn(g);
    populate(g);
}
void game_init(Game *g,unsigned seed){
    levels_select(0);
    memset(g,0,sizeof *g);
    g->seed=seed;g->sensitivity=1;
    g->unlocked[0]=g->unlocked[1]=1;
    begin_stage(g,1,0);
    g->scene=TITLE;
}
#include "motion.h"
/* Deluxe checks horizontal velocity in the ordinary fish update (406470).
   A current can pull a fish backwards. Keep its displayed heading separate
   from its route so a turn never redirects steering, collision or despawn. */
static void swim_pose(Fish *f,int sprite,float vx){
    if((unsigned)sprite>SPR_TUNA)return;
    int before=f->swimFacing?f->swimFacing:f->pos.facing;
    f->swimFacing=vx>15?1:vx< -15?-1:before;
    f->turn=fish_turn(f->turn,before,f->swimFacing,sprite,0);
}
static void move_fish(Game *g,Fish *f,const Group *a){
    Body *p=&f->pos;
    p->oldx=p->x;p->oldy=p->y;
    int kind=a->kind;
    if(kind==MINE&&f->cooldown){
        if(!--f->cooldown)f->active=0;
        return;
    }
    if(f->dazed){f->dazed--;return;}
    if(g->frozen && kind!=POWERUP && !shell(kind))return;
    f->age++;
    if(shell(kind)){oyster_update(g,f,a);return;}
    if(g->expanded&&a->fixed[0][0]&&f->wave<0)return;
    float dx=g->player.x-p->x,dy=g->player.y-p->y;
    float d2=dx*dx+dy*dy;
    float xSpeed=f->cruise*p->facing,ySpeed=sinf(f->age*.057f+f->drift)*36;
    int react=g->scene==PLAY&&!g->dying&&!g->entering;
    count_down(&f->tail);count_down(&f->inflated);count_down(&f->cooldown);
    if(a->edge!=SIDE){
        xSpeed=18*sinf(f->age*.08f+f->drift);
        ySpeed=a->edge==BOTTOM?-f->cruise:f->cruise;
    }else if(kind==TAIL||kind==BOSS||kind==FLYBY){
        ySpeed*=.35f;
        if(f->tail)xSpeed*=.56f;
        if((kind==TAIL||kind==BOSS)&&react&&p->facing*dx>0)
            ySpeed=clamp(dy*1.3f,-70,70);
    }else if(react){
        int close=d2<a->sight*a->sight;
        if(kind==PUFFER && d2<118*118 && !f->cooldown && !f->inflated){
            f->inflated=42;f->cooldown=145;
        }
        if(kind==PUFFER && f->inflated)xSpeed*=.2f;
        else if(close && p->facing*dx>0 && d2>1){
            int hungry=a->size>g->level->size[g->tier];
            float steer=hungry?(kind==CHASE?1.1f:.48f):-.45f;
            ySpeed=clamp(steer*f->cruise*dy/sqrtf(d2),-a->speedY,a->speedY);
            if(hungry&&kind==CHASE)xSpeed*=1.18f;
        }
    }
    int ability=g->special?ability_kind(g):DC_NONE;
    if(g->expanded&&g->stage==67&&react&&(kind==CHASE||kind==TAIL)){
        /* Orville's pull bends the path of predators as well as small fish.
           Lead one past an open oyster before moving out of the way. */
        if(ability==DC_PULL&&d2<360*360){
            float k=f->cruise*1.35f/sqrtf(d2+1);
            xSpeed=dx*k;ySpeed=dy*k;
            if(fabsf(xSpeed)>15)p->facing=xSpeed>0?1:-1;
        }else if(d2<330*330 && p->facing*dx>0)
            ySpeed=clamp(dy*1.8f,-f->cruise,f->cruise);
    }
    if(react&&kind<=POISON&&kind!=BOSS&&
       ((ability==DC_STING && dy>0 && dy<145 && fabsf(dx)<85) ||
        (ability==DC_INFLATE && d2<110*110))){
        f->dazed=HZ;
        if(ability==DC_INFLATE){
            float push=36.f/sqrtf(d2+1);
            p->x-=dx*push;p->y-=dy*push;
        }
        return;
    }
    if(react && (edible(g,f)||kind==MINE) && kind!=BOSS &&
       ((ability==DC_PULL && -g->player.facing*dx>=-12 && d2<270*270 && fabsf(dy)<94+.32f*fabsf(dx)) ||
        (ability==DC_LURE && kind!=MINE && d2<340*340))){
        float k=minimum(12,805/sqrtf(d2+1));
        p->vx=dx*k;p->vy=dy*k;
    }else{
        p->vx+=(xSpeed-p->vx)*.14f;
        p->vy+=(ySpeed-p->vy)*.14f;
    }
    swim_pose(f,a->sprite,p->vx);
    p->x+=p->vx/HZ;p->y+=p->vy/HZ;
    float rx=a->rx*a->scale,ry=a->ry*a->scale;
    if(a->edge==SIDE){
        float y=clamp(p->y,ry,g->level->height-ry);
        if(y!=p->y){p->y=y;p->vy=-p->vy;f->drift+=3.14159f;}
        if((p->facing<0 && p->x < -rx-15) || (p->facing>0 && p->x>g->level->width+rx+15))
            f->active=0;
    }else{
        p->x=clamp(p->x,rx,g->level->width-rx);
        if(p->y < -ry-15 || p->y>g->level->height+ry)f->active=0;
    }
}

static void finish(Game *g);
static void award(Game *g,const Body *at,int amount){
    if(g->score+amount<0)amount=-g->score;
    if(g->score+amount>9999999)amount=9999999-g->score;
    g->score+=amount;
    if(g->score>=ACH_SCORE)earn(g,ACH_POINTS);
    if(amount&&at)g->pops[g->popup++%POPUPS]=(Popup){at->x,at->y,amount,30};
    if(!g->timed && g->score>g->nextLife){
        g->nextLife+=g->score<12000?6000:12000;
        if(g->lives<99)g->lives++;
        sound(g,SND_LIFE);banner(g,"EXTRA LIFE!");
    }
}
static void points(Game *g,const Fish *f,int base){
    award(g,&f->pos,base*(g->doubleScore?2:1)*g->mult);
}
static void take_star(Game *g,const Body *at,int value){
    ++g->stars;
    if(!g->expanded&&g->awards.stars<ACH_CATCHES && ++g->awards.stars==ACH_CATCHES)earn(g,ACH_STARS);
    if(!g->pending)g->bite=9;
    sound(g,SND_STAR);
    if(g->timed&&!g->level->bonus&&stage_mode(g)!=DC_SURVIVAL&&stage_mode(g)!=DC_TICKETS){
        g->timeLeft+=3*HZ;
        banner(g,"+3 SEC");
    }else{
        int n=1+(int)(rnd(g)*(4.f*32768/32767));
        award(g,at,value*10*n*g->mult*(g->doubleScore?2:1));
    }
}
static void grow(Game *g,int base,int boss){
    if(g->level->bonus||g->scene!=PLAY)return;
    const Stage *s=g->level;
    g->food+=base*(g->doubleScore?2:1);
    if(g->food<0)g->food=0;
    if(g->expanded&&g->stage==67){
        if(g->pearls>=19)finish(g);
        return;
    }
    if(stage_mode(g)!=DC_TICKETS && stage_mode(g)!=DC_SURVIVAL &&
       g->food>=s->goal && (!s->finale||boss)){finish(g);return;}
    if(g->tier<2 && g->food>=s->threshold[g->tier]){
        ++g->tier;start_tips(g);g->grow=6;sound(g,SND_GROW);
        /* A group with no spawn rule at the previous size has no running
           clock. Start its delay now so the later predator waves arrive
           in sequence, particularly the 15 to 355 second waves in stage 56. */
        if(g->expanded)for(int i=0;i<s->count;i++){
            const Group *a=&s->groups[i];
            if(!a->cap[g->tier-1]&&a->cap[g->tier])
                g->spawn[i]=delay(g,a);
        }
        g->levelUpTick=g->ticks+1;g->levelUpX=g->player.x-g->camX;g->levelUpY=g->player.y-g->camera;
    }
    if(g->food>s->goal)g->food=s->goal;
}
static void frenzy(Game *g){
    if(g->streak<14)++g->streak;
    int mult=1+g->streak/7;
    if(mult>g->mult){
        sound(g,mult==2?SND_FRENZY:SND_DOUBLE_FRENZY);
        sound(g,SND_CHIME);
        g->frenzyTick=g->ticks+1;g->frenzyMult=mult;
    }
    g->mult=mult;
    g->chain=(g->streak%7==0)?50:33;
}
static void fade_frenzy(Game *g){
    if(!g->chain||--g->chain)return;
    if(g->streak>0)--g->streak;
    g->mult=1+g->streak/7;
    if(g->streak)g->chain=g->streak%7==0?47:(g->streak>7?9:11);
}
static void eat(Game *g,Fish *f,const Group *a){
    int group=f->group,kind=a->kind;
    if(g->level->bonus){
        if(a->limited)g->caught++;
    }else if(kind!=POWERUP && kind!=POISON && !shell(kind))g->caught++;
    g->taken[group]++;
    if((shell(kind)||kind==POWERUP)&&!g->pending)g->bite=9;
    ++g->foodCaught;
    if(shell(kind)){
        int prize=f->pearl;
        f->pearl=0;
        if(prize==EXTRA_LIFE){
            if(g->lives<99)g->lives++;
            banner(g,"EXTRA LIFE!");sound(g,SND_LIFE);
        }else{
            g->pearls++;sound(g,SND_PEARL);
            int value=a->food*(prize==BLACK_PEARL?5:1);
            points(g,f,value);
            if(prize==BLACK_PEARL)banner(g,"BLACK PEARL");
            grow(g,value,0);
        }
        return;
    }
    f->active=0;
    if(kind==POWERUP){
        sound(g,a->sprite==SPR_LIFE?SND_LIFE:SND_STAR);
        switch(a->sprite){
        case SPR_STAR: take_star(g,&f->pos,a->food);break;
        case SPR_LIFE:
            /* 4.0's tickets and mystery FreeLife bubbles share the life
               award at 41449E. They only spawn in Adventure. */
            if(g->timed&&!g->expanded){g->timeLeft+=10*HZ;banner(g,"+10 SEC");}
            else{if(g->lives<99)g->lives++;banner(g,"EXTRA LIFE!");}
            break;
        case SPR_2X: g->doubleScore=5*HZ;banner(g,"2X BONUS!");break;
        case SPR_SHIELD: g->shield=1;sound(g,SND_CHIME);break;
        case SPR_SPEED: g->boost=7*HZ;sound(g,SND_SPEED);banner(g,"SPEED BONUS");break;
        case SPR_FURY: g->fury=6*HZ;sound(g,SND_FURY);break;
        case SPR_STUN:
            g->frozen=4*HZ;sound(g,SND_STUN_BUBBLE);
            for(int j=0;j<MAX_FISH;j++){
                Fish *other=&g->fish[j];
                if(other->active && g->level->groups[other->group].kind==MINE &&
                   fabsf(other->pos.x-g->camX-WIDTH/2)<WIDTH/2 &&
                   fabsf(other->pos.y-g->camera-VIEW_H*.5f)<VIEW_H*.5f){
                    other->cooldown=12;sound(g,SND_MINE);
                }
            }
            break;
        }
        return;
    }
    sound(g,SND_BITE);
    if(!g->expanded&&a->sprite==SPR_SHARK && g->awards.sharks<ACH_CATCHES &&
       ++g->awards.sharks==ACH_CATCHES)earn(g,ACH_SHARKS);
    points(g,f,a->food);
    if(a->school && f->wave>0){
        int left=0;
        for(int j=0;j<MAX_FISH;j++){
            const Fish *other=&g->fish[j];
            if(other->active && other->group==group && other->wave==f->wave)left++;
        }
        for(int j=0;j<g->pending;j++)if(g->meal[j].active&&g->meal[j].group==group&&
                                      g->meal[j].wave==f->wave)left++;
        if(!left){award(g,&f->pos,500);sound(g,SND_SCHOOL);banner(g,"SCHOOL BONUS!");}
    }
    if(kind==GOLDEN)banner(g,"GOLDEN MINNOW");
    grow(g,a->food,kind==BOSS);
}
/* 415745 accepts up to five prey. Scoring and growth are dispatched by
   412720 at the configured eatFinishFrame of the 15 fps animation. */
static void queue_bite(Game *g,Fish *f){
    if(g->pending==5)return;
    if(!g->pending){
        g->bite=12;g->biteWait=2*g->level->finishFrame;
    }
    g->meal[g->pending]=*f;
    if(shell(g->level->groups[f->group].kind)){
        g->claim[g->pending]=(int)(f-g->fish);
        f->cooldown=1;
    }else{
        g->claim[g->pending]=-1;
        frenzy(g);
        f->active=0;
    }
    g->pending++;
}
/* Deluxe 439C00 picks one of three images for the selected size.
   Keep world coordinates so a moving camera leaves the burst at the bite. */
static void chomp(Game *g,int size,float dx){
    Chomp *c=&g->chomps[g->chompCount++%CHOMPS];
    c->tick=g->ticks;
    c->x=g->player.x+dx;
    c->y=g->player.y+30*random_unit(&g->chompSeed)-15;
    c->frame=size*3+(int)(3*random_unit(&g->chompSeed));
    c->drift=random_unit(&g->chompSeed);
}
/* 412934..412C01 rolls once for the entire completed bite. The largest
   prey determines the artwork, even if this bite makes the player grow. */
static void chomp_bite(Game *g,int count,float largest){
    if(!count)return;
    int size=(largest>g->level->size[0])+(largest>g->level->size[1]);
    if(count<3 && size<2 && random_unit(&g->chompSeed)>=(size?.65f:.50f))return;
    float dx=(g->player.vx>0?1.f:-15.f)+30*random_unit(&g->chompSeed)-15;
    chomp(g,size,dx);
}
static void swallow(Game *g){
    int count=0;
    float largest=0;
    for(int i=0;i<g->pending;i++){
        Fish *f=&g->meal[i];
        const Group *a=&g->level->groups[f->group];
        if(!shell(a->kind) && a->kind!=POWERUP){
            count++;
            if(a->size>largest)largest=a->size;
        }
        eat(g,f,a);
        if(g->claim[i]>=0){
            Fish *original=&g->fish[g->claim[i]];
            original->pearl=original->cooldown=0;
        }
    }
    chomp_bite(g,count,largest);
    g->pending=g->biteWait=0;
}
/* A fatal contact interrupts the animation before its finish frame. The
   uncollected oyster prize stays in its shell for another attempt. */
static void cancel_bite(Game *g){
    for(int i=0;i<g->pending;i++){
        const Fish *f=&g->meal[i];
        if(g->claim[i]>=0)g->fish[g->claim[i]].cooldown=0;
        else if(g->level->groups[f->group].school)break_school(g,f);
    }
    g->pending=g->biteWait=g->bite=0;
}
static void reset_frenzy(Game *g){
    g->mult=1;g->chain=g->streak=0;
}
static void hurt(Game *g){
    if(g->invuln || g->dying || g->fury || g->grow)return;
    if(g->shield){g->shield=0;g->invuln=HZ*2;sound(g,SND_STUN);return;}
    if(g->special&&ability_kind(g)==DC_INFLATE)return;
    /* Deluxe 4.0 ends either kind of bonus on a fatal hit (4115C3). */
    if(g->scene==PLAY&&(stage_mode(g)==DC_TICKETS||stage_mode(g)==DC_TIMED_BONUS)){
        cancel_bite(g);finish(g);return;
    }
    reset_frenzy(g);
    sound(g,SND_EATEN);
    if(g->level->bonus){
        g->stun=22;g->invuln=40;g->player.vx=g->player.vy=0;sound(g,SND_STUN);
    }else{
        cancel_bite(g);
        g->dying=44;g->deaths++;
        if(!g->timed)g->lives--;
    }
}
static void contact(Game *g,Fish *f,const Group *a){
    Body *p=&g->player,*q=&f->pos;
    int kind=a->kind;
    if(kind==MINE && f->cooldown)return;
    float scale=scale_of_player(g),hw=g->level->rx*scale,hh=g->level->ry*scale;
    float dx=p->x-q->x,dy=p->y-q->y;
    float rx=a->rx*a->scale,ry=a->ry*a->scale;
    if(shell(kind)){oyster_contact(g,f,a);return;}
    int safe=edible(g,f);
    if((kind==TAIL||kind==BOSS)&& !safe && !f->tail &&
       dx*q->facing<-.47f*rx && fabsf(dx)<rx+.8f*hw && fabsf(dy)<ry+.6f*hh){
        f->tail=60;points(g,f,100);sound(g,SND_BITE);banner(g,"TAIL BITE!");return;
    }
    if(safe&&kind!=POWERUP){
        if(g->expanded&&g->stage==47&&!g->special)return;
        if(mouth_over(g,q->x+q->facing*a->bodyX*a->scale,q->y+a->bodyY*a->scale,rx,ry))
            queue_bite(g,f);
        return;
    }
    if(safe||kind==POISON){
        dx+=p->facing*hw*.46f;
        rx=rx*.88f+hw*.62f;ry=ry*.88f+hh*.68f;
    }else{
        if(kind==TAIL||kind==BOSS)dx-=q->facing*rx*.46f;
        rx=rx*.56f+hw*.68f;ry=ry*.55f+hh*.64f;
    }
    if(fabsf(dx)>rx||fabsf(dy)>ry||dx*dx/(rx*rx)+dy*dy/(ry*ry)>1)return;
    if(safe){eat(g,f,a);return;}
    if(g->invuln || g->fury || g->grow || f->dazed || g->frozen)return;
    if(kind==POISON){
        f->active=0;g->confused=3*HZ;reset_frenzy(g);
        points(g,f,-10);banner(g,"POISONED!");sound(g,SND_POISON);
    }else if(kind==JELLY || f->inflated){
        sound(g,kind==JELLY?SND_STUN:SND_PUFFER);
        g->stun=kind==JELLY?28:12;g->invuln=g->stun+18;
        p->vx=(dx<0?-1:1)*245;p->vy=(dy<0?-1:1)*180;g->dash=0;
        reset_frenzy(g);
        if(f->inflated)points(g,f,-10);
    }else{
        if(kind==MINE){f->cooldown=12;sound(g,SND_MINE);}
        hurt(g);
        /* 413338 uses the player's current size when a predator eats it. */
        if(kind!=MINE && g->dying)chomp(g,g->tier,0);
    }
}
/* Only a school eaten in full by the player awards the clear bonus. */
static void break_school(Game *g,const Fish *f){
    if(f->wave<=0)return;
    int id=f->wave;
    for(int k=0;k<MAX_FISH;k++){
        Fish *b=&g->fish[k];
        if(b->active&&b->group==f->group&&b->wave==id)b->wave=-id;
    }
    /* A schoolmate can escape while the last bite is still queued. */
    for(int k=0;k<g->pending;k++){
        Fish *b=&g->meal[k];
        if(b->group==f->group&&b->wave==id)b->wave=-id;
    }
}
/* Jellyfish can stun a pursuing predator. Suction can pull mines into fish.
   Removing limited prey without credit lets another one enter the stage. */
static void hazard_contacts(Game *g,Fish *hazard,int mine){
    if(hazard->cooldown||g->frozen)return;
    for(int j=0;j<MAX_FISH;j++){
        Fish *f=&g->fish[j];
        if(!f->active||f->dazed)continue;
        const Group *a=&g->level->groups[f->group];
        if(a->kind>POISON || (mine && a->kind==BOSS))continue;
        if(fabsf(hazard->pos.x-f->pos.x)>14+a->rx*a->scale*.65f ||
           fabsf(hazard->pos.y-f->pos.y)>19+a->ry*a->scale*.65f)continue;
        if(mine){
            if(a->school)break_school(g,f);
            f->active=0;hazard->cooldown=12;sound(g,SND_MINE);break;
        }
        if(a->size>g->level->size[g->tier]){
            f->dazed=36;hazard->cooldown=45;break;
        }
    }
}
/* Stage 15, 22 and 26 shrimp can stay in the water for minutes. The
   Windows limit of 400 for a single group would fill all 100 PSP slots
   and block other fish. Let oversized pools share the remaining slots
   after the regular groups have room for their authored peak counts. */
static int spawn_cap(const Game *g,const Group *a){
    if(hidden_life(g,a))return 0;
    int tier=g->tier;
    int cap=minimum(a->cap[tier],a->pool);
    if(!g->expanded||a->pool<=MAX_FISH||!cap)return cap;
    int slots=MAX_FISH,large=0;
    for(int j=0;j<g->level->count;j++){
        const Group *b=&g->level->groups[j];
        if(b->pool>MAX_FISH && b->cap[tier])large++;
        else if(b->fixed[0][0]){
            for(int i=0;i<PLACEMENTS && b->fixed[i][0];i++)slots--;
        }else slots-=minimum(b->cap[tier],b->pool);
    }
    return slots<large?1:minimum(cap,slots/large);
}
static void update_school(Game *g){
    int count[GROUPS]={0};
    const Stage *s=g->level;
    for(int j=0;j<MAX_FISH;j++){
        Fish *f=&g->fish[j];
        if(!f->active)continue;
        const Group *a=&s->groups[f->group];
        move_fish(g,f,a);
        if(f->active && (a->kind==MINE||a->kind==JELLY))
            hazard_contacts(g,f,a->kind==MINE);
        if(a->school&&!f->active)break_school(g,f);
        if(f->active && !g->dying && !g->entering)contact(g,f,a);
        if(g->scene!=PLAY)return;
        if(f->active)count[f->group]++;
    }
    for(int i=0;i<g->pending;i++)count[g->meal[i].group]++;
    for(int i=0;i<s->count;i++){
        const Group *a=&s->groups[i];
        if(shell(a->kind))continue;
        count_down(&g->spawn[i]);
        if(g->spawn[i])continue;
        int room=spawn_cap(g,a)-count[i];
        if(a->limited)room=minimum(room,a->pool-g->taken[i]-count[i]);
        if(room>0){
            spawn_wave(g,i,minimum(room,a->school?a->school:1));
            if(a->kind==TAIL||a->kind==BOSS)sound(g,SND_WARNING);
            g->spawn[i]=delay(g,a);
        }
    }
}
#include "endstage.h"
#include "flow.h"
void game_step(Game *g,Pad pad){
    g->sounds=0;
    if(g->scene!=PLAY&&g->scene!=FLEE&&g->scene!=MERMAID&&g->scene!=CLEARING){
        menu_input(g,pad.press);return;
    }
    if(pad.press&START){g->pausedFrom=g->scene;g->scene=PAUSE;g->choice=0;return;}
    if(!g->expanded&&g->scene!=CLEARING && g->awards.ticks<ACH_PLAY_TICKS &&
       ++g->awards.ticks==ACH_PLAY_TICKS)earn(g,ACH_HOURS);
    ++g->ticks;g->oldcam=g->camera;g->oldX=g->camX;
    fade_frenzy(g);
    count_down(&g->noticeTicks);count_down(&g->bite);
    if(g->boost&&!--g->boost)sound(g,SND_SPEED_END);
    if(g->fury&&!--g->fury)sound(g,SND_FURY_END);
    count_down(&g->doubleScore);count_down(&g->frozen);
    for(int i=0;i<POPUPS;i++)count_down(&g->pops[i].ticks);
    if(g->scene==CLEARING){
        g->player.oldx=g->player.x;g->player.oldy=g->player.y;
        if(g->clearTimer==46)sound(g,SND_SPAWN);
        if(!--g->clearTimer)results(g);
        return;
    }
    if(g->scene==PLAY){
        if(!g->entering)++g->tipTicks;
        int mode=stage_mode(g);
        if(mode!=DC_TICKETS&&(mode!=DC_SURVIVAL||(!g->dying&&!g->entering)))count_down(&g->timeLeft);
        if(mode!=DC_TICKETS&&(g->timed||g->level->bonus||mode==DC_SURVIVAL)){
            if(!g->timeLeft){
                if(g->level->bonus||mode==DC_SURVIVAL)finish(g);
                else{g->failed=1;stage_clear(g);}
                return;
            }
            if(g->timeLeft<=10*HZ&&g->timeLeft%HZ==0)sound(g,SND_TIMER);
        }
    }
    Scene before=g->scene;
    if(g->biteWait&&!--g->biteWait)swallow(g);
    if(before!=g->scene)return;
    if(g->level->bonus&&g->caught>=g->level->goal){finish(g);return;}
    if(g->dying){
        if(!--g->dying){
            if(g->lives<=0){g->failed=1;results(g);return;}
            respawn(g);entrance_start(g,0);sound(g,SND_SPAWN);
        }
    }else if(g->entering)entrance_step(g);
    else{
        int beforeTurn=g->player.facing;
        move_player(g,pad);
        g->turn=g->bite?0:fish_turn(g->turn,beforeTurn,g->player.facing,g->level->sprite,1);
    }
    if(g->scene!=PLAY){clear_school(g);return;}
    update_school(g);
    if(g->level->bonus && g->caught>=g->level->goal)finish(g);
}
