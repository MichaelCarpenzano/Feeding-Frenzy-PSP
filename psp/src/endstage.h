#pragma once
/* The manager does not leave the playfield at the final bite. Clear the
   counted schools, process the discretionary bonus, then show the splat. */
static void credit_stage(Game *g){
    if(!g->timed){
        g->foodBank+=g->foodCaught;
        if(g->foodBank>FOOD_MAX)g->foodBank=FOOD_MAX;
        if(g->profile)g->profile->foodBank=g->foodBank;
    }
    if(g->stage<stage_count(g) && (unsigned)g->stage>=g->unlocked[g->timed])
        g->unlocked[g->timed]=g->stage+1;
    chapter_awards(g);
}
static const int aquarium_minimum[]={0,500,1500,3000,4000,10000};
static int aquarium_count(int bank){
    int n=1;
    while(n<6 && bank>=aquarium_minimum[n])n++;
    return n;
}
static void results(Game *g){
    g->choice=0;g->menuTicks=0;
    if(g->failed){
        g->scene=LOST;sound(g,SND_GAMEOVER);return;
    }
    int previous=g->foodBank;
    credit_stage(g);
    if(g->level->bonus&&g->timed)g->timeLeft+=g->banked;
    if((stage_mode(g)==DC_TICKETS||stage_mode(g)==DC_SURVIVAL)&&g->timed)
        g->timeLeft=g->banked;
    g->scene=CLEARED;
    for(int i=aquarium_count(previous);i<aquarium_count(g->foodBank);i++){
        g->saver=i;g->scene=SAVER;sound(g,SND_LIFE);
    }
    sound(g,SND_OUTRO);
}
static void stage_clear(Game *g){
    g->scene=CLEARING;g->clearTimer=4*HZ;
    if(!g->failed)sound(g,SND_CLEAR);
}
static void finish(Game *g){
    if(g->scene!=PLAY)return;
    if(stage_mode(g)==DC_SURVIVAL||stage_mode(g)==DC_TICKETS){
        stage_clear(g);return;
    }
    if(g->level->bonus){
        if(g->caught==g->level->goal){
            g->bonusPoints=g->timeLeft*50/HZ;
            award(g,NULL,g->bonusPoints);
        }
        stage_clear(g);return;
    }
    g->scene=FLEE;
    g->food=g->level->goal;
    g->frozen=g->stun=g->noticeTicks=0;
    sound(g,SND_STAR);
}
static void mermaid_or_clear(Game *g){
    /* 4.0 routes challenges through the same deathless round check. */
    if(g->timed||g->deaths){stage_clear(g);return;}
    const Stage *s=g->level;
    int dir=g->player.x<s->width*.5f?1:-1;
    /* 43A640 places the 300x100 sprite by its top left. Body uses centers. */
    float y=clamp(g->player.y-100,0,s->height-300);
    g->mermaid=body(dir>0?-150:s->width+150,y+50,dir);
    g->mermaid.vx=dir*100;
    g->mermaidSpeed=between(g,s->mermaidMin,s->mermaidMax);
    g->scene=MERMAID;g->mermaidActive=1;g->dropTimer=HZ/2;
    sound(g,SND_MERMAID);
}
static void mermaid_step(Game *g){
    const Stage *s=g->level;
    Body *m=&g->mermaid;
    g->mermaidTime++;
    if(g->mermaidActive){
        m->oldx=m->x;
        m->vx=m->facing*minimum(g->mermaidSpeed,fabsf(m->vx)+s->mermaidAccel/HZ);
        m->x+=m->vx/HZ;
        if(m->x<-150||m->x>s->width+150)g->mermaidActive=0;
        count_down(&g->dropTimer);
        int visible=m->facing>0?(m->x>100&&m->x<s->width):(m->x>0&&m->x<s->width-100);
        if(!g->dropTimer&&visible){
            for(int i=0;i<MAX_STARS;i++){
                Body *d=&g->drop[i];
                if(d->facing)continue;
                *d=body(m->x-30*m->facing,m->y,1);g->dropAge[i]=0;
                g->dropMax[i]=between(g,170,220);
                d->vx=-m->vx*between(g,.3f,.6f);d->vy=-140;
                break;
            }
            g->dropTimer=HZ/2;
        }
    }
    int active=g->mermaidActive;
    for(int i=0;i<MAX_STARS;i++){
        Body *d=&g->drop[i];
        if(!d->facing)continue;
        d->oldx=d->x;d->oldy=d->y;
        d->vy=minimum(g->dropMax[i],d->vy+s->starAccel/HZ);d->x+=d->vx/HZ;d->y+=d->vy/HZ;
        float size=20*clamp(g->dropAge[i]++/18.f,.1f,1);
        if(mouth_over(g,d->x,d->y,size,size)){
            ++g->foodCaught;take_star(g,d,s->starValue);d->facing=0;
        }else if(d->y>s->height+20)d->facing=0;
        else ++active;
    }
    if(!active)stage_clear(g);
}
static void clear_school(Game *g){
    int counted=0;
    for(int i=0;i<MAX_FISH;i++){
        Fish *f=&g->fish[i];
        if(!f->active)continue;
        const Group *a=&g->level->groups[f->group];
        if(shell(a->kind))continue;
        if(g->expanded&&a->fixed[0][0]&&f->wave<0)continue;
        if(a->edge!=SIDE){
            move_fish(g,f,a);
            if(f->active&&a->kind==POWERUP&&!g->dying)contact(g,f,a);
            continue;
        }
        Body *b=&f->pos;
        ++f->age;b->oldx=b->x;b->oldy=b->y;
        int exitDir=b->x<g->camX+WIDTH*.5f?-1:1;
        b->vx=exitDir*2.5f*fmaxf(1,a->fast);
        swim_pose(f,a->sprite,b->vx);
        b->facing=exitDir;
        b->x+=b->vx/HZ;
        if(b->x < -a->rx*a->scale || b->x>g->level->width+a->rx*a->scale){
            if(a->school)break_school(g,f);
            f->active=0;
        }
        if(f->active && edible(g,f))contact(g,f,a);
        if(f->active)++counted;
    }
    if(g->scene==FLEE&&!counted&&!g->pending)mermaid_or_clear(g);
    else if(g->scene==MERMAID)mermaid_step(g);
}
