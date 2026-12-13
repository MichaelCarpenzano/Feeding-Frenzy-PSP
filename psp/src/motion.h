#pragma once
/* Private to game.c. */

/* 4123FD..41248E. Keep momentum direction. At rest the PSP can also aim the
   first dash with the nub. With no direction the PC falls back to facing. */
static void motion_dash(Body *p,Pad aim,float maximum){
    float speed=sqrtf(p->vx*p->vx+p->vy*p->vy);
    if(speed<.0001f){
        p->vx=aim.x;p->vy=aim.y;
        speed=sqrtf(aim.x*aim.x+aim.y*aim.y);
        if(speed<.0001f){p->vx=(float)p->facing;p->vy=0;speed=1;}
    }
    float k=3*(speed>maximum?speed:maximum)/speed;
    p->vx*=k;p->vy*=k;
}

/* 410690. Steer is the PC's dimensionless input, not a target velocity.
   Drag is applied once per update, including when changing direction. */
static void motion_velocity(Body *p,const Stage *s,Pad steer,float dt,
                            float gain,float maximum,int half_drag){
    p->vx+=steer.x*s->accel*dt;
    p->vy+=steer.y*s->accel*dt;
    float speed2=p->vx*p->vx+p->vy*p->vy;
    float drag=s->drag+speed2*s->fluid*gain;
    if(half_drag)drag*=.5f;
    float speed=sqrtf(speed2);
    if(speed<=drag){p->vx=p->vy=0;return;}
    float k=minimum(speed-drag,maximum*gain)/speed;
    p->vx*=k;p->vy*=k;
}

/* PSP adapter after pad_decode's radial dead zone. Overcome dry drag without
   nudging a centered stick. Full tilt is 75 relative mouse pixels at 30 Hz. */
static Pad motion_stick(const Stage *s,Pad pad){
    float r=sqrtf(pad.x*pad.x+pad.y*pad.y);
    if(r>0){
        float t=minimum(r,1),base=s->drag*HZ/s->accel;
        float k=(base+(5-base)*t*(.4f+.6f*t))/r;
        pad.x*=k;pad.y*=k;
    }
    return pad;
}

static float motion_gain(const Game *g){
    static const float gains[4]={.80f,1.10f,1.30f,1.55f};
    return gains[g->sensitivity];
}

static void follow_player(Game *g){
    const Body *p=&g->player;
    g->camera=clamp(clamp(g->camera,p->y-(VIEW_H-150),p->y-150),0,g->level->height-VIEW_H);
    g->camX=clamp(clamp(g->camX,p->x-490,p->x-310),0,g->level->width-WIDTH);
    if(g->level->width<WIDTH)g->camX=(g->level->width-WIDTH)*.5f;
}

/* 411FAE..412048 places the top left using the outgoing frame height.
   Windows recordings show 60% scale on stage entry and zero after death.
   Convert to the center of the new frame, used throughout the PSP port. */
static void entrance_start(Game *g,int fresh){
    const Stage *s=g->level;
    float k=scale_of_player(g);
    float top=-50-(fresh?1.2f*s->halfHeight:0);
    g->player=body(s->width*.5f+k*s->halfWidth,top+k*s->halfHeight,1);
    g->entering=1;
    g->invuln=3*HZ;
}

/* State 4, 412261..412343. The extra downward velocity is applied after
   ordinary drag and the speed limit. State 5 keeps momentum and allows input. */
static void entrance_step(Game *g){
    Body *p=&g->player;
    const Stage *s=g->level;
    p->oldx=p->x;p->oldy=p->y;
    motion_velocity(p,s,(Pad){0},1.f/HZ,motion_gain(g),s->speed,0);
    p->vy+=100;
    p->y+=p->vy/HZ;
    if(p->y>.4f*s->height){
        g->entering=0;
        g->invuln=3*HZ;
        follow_player(g);
    }
}

static void move_player(Game *g,Pad pad){
    Body *p=&g->player;
    const Stage *s=g->level;
    p->oldx=p->x;p->oldy=p->y;
    count_down(&g->wait);count_down(&g->dash);count_down(&g->grow);
    count_down(&g->invuln);count_down(&g->stun);count_down(&g->confused);
    if(g->special)g->special--;
    else if(g->charge<MAX_CHARGE)g->charge++;
    if(g->stun)pad=(Pad){0};
    int primary=pad.press&(DASH|ACCEPT);
    if(g->confused && primary){
        g->confused=g->confused>18?g->confused-18:0;
        primary=0; /* 4104A0: recovery consumes the press. */
    }
    if((pad.press&SPECIAL)&&ability_kind(g)!=DC_NONE&&g->charge>=48&&!g->special){
        g->special=14+g->charge/8;g->charge=0;
        sound(g,SND_SUCTION);
    }
    float maximum=s->speed*((g->boost||g->fury)?1.45f:1);
    if(primary&&!g->wait&&!g->special&&!g->fury){
        g->dash=8;g->wait=12;
        motion_dash(p,pad,maximum);
        sound(g,SND_DASH);
    }
    Pad steer=motion_stick(s,pad);
    if(g->confused){steer.x*=-.7f;steer.y*=-.7f;}
    /* A 0.25 s timer decremented before physics stays positive for 7 steps. */
    motion_velocity(p,s,steer,1.f/HZ,motion_gain(g),maximum,g->dash>1);
    if(!g->special && fabsf(p->vx)>15)p->facing=p->vx>0?1:-1;
    float k=scale_of_player(g);
    float rx=(s->rx+8)*k,ry=s->ry*k;
    p->x+=p->vx/HZ;p->y+=p->vy/HZ;
    if(p->x<rx||p->x>s->width-rx)p->vx=0;
    if(p->y<ry||p->y>s->height-ry)p->vy=0;
    p->x=clamp(p->x,rx,s->width-rx);p->y=clamp(p->y,ry,s->height-ry);
    follow_player(g);
}
