/* Bot test with ordinary spawns. Reads world positions, writes pad inputs only. */
#include "../src/game.c" /* Use the private movement law for steering forecasts. */
#include <math.h>
#include <stdio.h>
#include <assert.h>

/* Project current threats for half a second. Allow room for turns and check
   the head, not the whole body, when steering around a tail-bite target. */
static float danger(const Game *g,Pad move){
    const Stage *s=g->level;
    float scale=scale_of_player(g),hw=scale*s->rx,hh=scale*s->ry;
    /* Only predict our own motion. No future spawns or game RNG. */
    Game projected=*g;
    float cost=0;
    for(int tick=1;tick<=15;tick++){
        move_player(&projected,move);
        move.press=0;
        Body p=projected.player;
        if(!(tick%2) || g->invuln>tick || g->fury>tick || g->frozen>tick)continue;
        for(int i=0;i<MAX_FISH;i++){
            const Fish *f=&g->fish[i];
            if(!f->active||f->dazed>tick)continue;
            const Group *a=&s->groups[f->group];
            int kind=a->kind;
            if(kind==MINE && f->cooldown)continue;
            if(shell(kind)){
                if(f->shellPhase==OPEN && abs(f->timer-tick)<=1 &&
                   overlaps(p.x-f->pos.x,p.y-f->pos.y,hw+10,hh+10,a->hot))cost+=16-tick;
                continue;
            }else if(edible(g,f) && !(kind==PUFFER && f->cooldown<=tick))continue;
            float dx=p.x-f->pos.x-f->pos.vx*tick/HZ;
            float dy=p.y-f->pos.y-f->pos.vy*tick/HZ;
            float rx=a->rx*a->scale,ry=a->ry*a->scale;
            if(kind==TAIL||kind==BOSS)dx-=f->pos.facing*.46f*rx;
            dx/=(.56f*rx+.68f*hw+24);dy/=(.55f*ry+.64f*hh+24);
            cost+=fmaxf(0,1-dx*dx-dy*dy)*(16-tick);
        }
    }
    return cost;
}

static Pad chase(const Game *g){
    if(g->dying||g->entering||g->stun>1)return (Pad){0};
    float x=0,y=0,best=1e12f;
    int target=0;
    const Stage *s=g->level;
    for(int i=0;i<MAX_FISH;i++){
        const Fish *f=&g->fish[i];
        if(!f->active || !edible(g,f))continue;
        const Group *a=&s->groups[f->group];
        if(s->bonus&&!a->limited)continue;
        float dx=f->pos.x-g->player.x,dy=f->pos.y-g->player.y;
        float ahead=fminf(.42f,.05f+sqrtf(dx*dx+dy*dy)*.0015f);
        dx+=ahead*f->pos.vx;dy+=ahead*f->pos.vy;
        float cost=dx*dx+dy*dy;
        if(s->bonus&&a->kind<=GOLDEN&&s->halfWidth*scale_of_player(g)>75){
            /* Aim the jaws at the prey. Do not chase with the player's
               center, especially when swimming as the large orca. */
            float k=scale_of_player(g);
            float mx=(s->halfWidth-(s->hot[0]+s->hot[2])*.5f)*k;
            float my=(s->hot[1]+s->hot[3])*.5f*k;
            int dir=dx<0?-1:1;
            float reach=a->rx*a->scale+(s->hot[2]-s->hot[0])*k*.5f;
            if(fabsf(dx)<mx-reach)continue;
            dx-=dir*mx;dy-=my;
            cost=dx*dx+dy*dy;
            if(g->player.facing!=dir)cost+=900;
        }
        /* In the expansion a stream of shrimp can keep us chasing the
           nearest five-point bite while food worth 60 passes by. */
        if(g->expanded && !s->bonus && a->kind<POISON)
            cost*=10.f/fmaxf(a->food,1.f);
        if(a->kind==BOSS)cost*=.001f;
        if(a->kind==POWERUP && !a->limited)
            cost*=a->sprite==SPR_SHIELD||a->sprite==SPR_FURY||a->sprite==SPR_LIFE||a->sprite==SPR_STUN?.18f:6;
        if(g->expanded && g->timed && a->sprite==SPR_STAR)cost*=.015f;
        if(a->kind==GOLDEN)cost*=.13f;
        if(shell(a->kind)){
            dx+=2.5f*a->scale;dy+=16.5f*a->scale;
            cost=dx*dx+dy*dy;
            if(f->timer<4+sqrtf(cost)/16)continue;
            if(!s->bonus)cost*=f->pearl==EXTRA_LIFE?.2f:8;
        }
        if(f->pos.x<0||f->pos.x>s->width)cost+=100000;
        if(cost<best){best=cost;x=dx;y=dy;target=1;}
    }
    if(!target){x=s->width*.5f-g->player.x;y=s->height*.5f-g->player.y;}
    /* Lead our own inertia when changing course. Dash follows momentum and
       suction locks facing, so use each only when already aligned. */
    const Body *p=&g->player;
    float d=sqrtf(x*x+y*y),v=sqrtf(p->vx*p->vx+p->vy*p->vy);
    unsigned key=0;
    if(g->confused>1){
        if(g->ticks%2==0)key=DASH;
    }else if(!g->special){
        if(g->stage>=9 && g->charge>=48 && d<270 && p->facing*x>0 && fabsf(y)<100)
            key=SPECIAL;
        else if(g->wait<=1 && !g->fury && d>90 && x*p->vx+y*p->vy>=.9f*d*v)
            key=DASH;
    }
    x-=.095f*p->vx;y-=.095f*p->vy;
    d=sqrtf(x*x+y*y);
    float k=127/fmaxf(d,24);
    int sign=g->confused>(key==DASH?19:1)?-1:1;
    Pad chosen=pad_decode(128+sign*(int)(x*k),128+sign*(int)(y*k),0,0,key);
    /* A ticket stage finishes on a hit. After two minutes keep feeding
       but stop avoiding predators. Never change the player's health. */
    if(!g->shield && g->invuln<=15 && !(stage_mode(g)==DC_TICKETS && g->ticks>120*HZ)){
        best=danger(g,chosen);
        /* A collision forecast takes priority over a dash or special. */
        for(int i=0;best>0 && i<12;i++){
            float angle=i*.523599f;
            int ax=(int)(127*cosf(angle)),ay=(int)(127*sinf(angle));
            Pad move=pad_decode(128+ax,128+ay,0,0,0);
            float cost=danger(g,move)+1-(move.x*x+move.y*y)/fmaxf(d,1);
            if(cost<best){best=cost;chosen=move;}
        }
    }
    return chosen;
}

/* Loading maps advance on their own. Use a full press and release for any
   remaining Continue prompts, including a normal retry after losing lives. */
static void enter_play(Game *g){
    for(int i=0;i<6*HZ && g->scene!=PLAY;i++){
        int loading=g->scene==MAP && g->menuTicks<2*HZ;
        unsigned key=(!loading && (i%2))?ACCEPT:0;
        game_step(g,(Pad){.press=key});
    }
}

/* Run an entire Director's Cut campaign. As in main.c, the loader and
   blank profiles are supplied before the main menu. From that point on
   the only input to the engine is the controller, including Continue. */
static int directors_cut_run(const char *pack,unsigned seed){
    if(!dlc_load(pack))return 1;
    for(int timed=0;timed<2;timed++){
        Profile original,dc;
        profile_defaults(&original);profile_defaults(&dc);
        Game g;
        game_init(&g,seed);
        g.directorsCutInstalled=1;
        g.profile=&original;g.otherProfile=&dc;
        g.otherUnlocked[0]=g.otherUnlocked[1]=1;
        if(timed)game_step(&g,(Pad){.press=NEXT});
        game_step(&g,(Pad){.press=CHANGE});
        assert(g.scene==TITLE && g.menu==7+timed);
        int retries=0,total=0,lowest=0;
        const char *name=timed?"Time Attack":"Adventure";
        for(int stage=1;stage<=DC_STAGES;stage++){
            int stageTicks=0;
            do{
                if(g.scene==LOST){
                    if(timed||!g.continues)break;
                    ++retries;
                }
                enter_play(&g);
                assert(g.scene==PLAY && g.expanded && g.timed==timed && g.stage==stage);
                while(g.scene==PLAY && ++stageTicks<15*60*HZ)game_step(&g,chase(&g));
                for(int k=0;(g.scene==FLEE||g.scene==MERMAID||g.scene==CLEARING) && k<30*HZ;k++)
                    game_step(&g,(Pad){0});
                if(g.scene==SAVER)game_step(&g,(Pad){.press=ACCEPT});
            }while(g.scene==LOST);
            total+=stageTicks;
            printf("%-11s %02d %-28s %6.1fs  food %4d/%d  caught %3d  lives %2d  deaths %2d",
                   name,stage,g.level->title,stageTicks/(float)HZ,g.food,g.level->goal,
                   g.caught,g.lives,g.deaths);
            if(stage_mode(&g)==DC_TICKETS){
                printf("  tickets %d",ticket_count(&g));
                assert(!timed || (!ticket_count(&g) && g.banked==g.timeLeft));
            }
            if(stage==67)printf("  pearls %d",g.pearls);
            if(timed){
                printf("  clock %.1fs",g.timeLeft/(float)HZ);
                if(stage==1||g.timeLeft<lowest)lowest=g.timeLeft;
            }
            if(g.scene!=CLEARED || (stage==67 && g.pearls!=19)){
                printf("  FAIL (scene %d, seed %u)\n",g.scene,seed);
                return 2;
            }
            putchar('\n');
            if(stage<DC_STAGES)assert(g.unlocked[timed]==(unsigned)stage+1);
            assert(g.otherUnlocked[0]==1 && g.otherUnlocked[1]==1);
            assert(!g.awards.mask && !g.newAwards);
        }
        game_step(&g,(Pad){.press=ACCEPT});
        assert(g.scene==DONE && g.unlocked[timed]==DC_STAGES);
        printf("PASS: Director's Cut %s, continuous 1-80, seed %u, %d continues, %.1fs in play, score %d",
               name,seed,retries,total/(float)HZ,g.score);
        if(timed)printf(", minimum clock at results %.1fs",lowest/(float)HZ);
        putchar('\n');
        game_step(&g,(Pad){.press=ACCEPT});
        if(g.scene==ENTRY)game_step(&g,(Pad){.press=ACCEPT});
        if(g.scene==SCORES)game_step(&g,(Pad){.press=BACK});
        assert(g.scene==TITLE && !g.expanded && g.profile==&original && g.unlocked[0]==1 && g.unlocked[1]==1);
    }
    return 0;
}

int main(int argc,char **argv){
    if(!levels_load(argc>1?argv[1]:"dist/FeedingFrenzy/levels.bin"))return 1;
    if(argc>=4 && !strcmp(argv[2],"--dc"))
        return directors_cut_run(argv[3],argc>4?(unsigned)strtoul(argv[4],NULL,10):3);
    unsigned seed=argc>2?(unsigned)strtoul(argv[2],NULL,10):2;
    for(int timed=0;timed<=1;timed++){
        Game g;
        game_init(&g,seed);
        if(timed)game_step(&g,(Pad){.press=CHANGE});
        int retries=0,bonusClear=0;
        unsigned announced=0;
        for(int stage=1;stage<=STAGES;stage++){
            int trial;
            for(trial=0;trial<24;trial++){
                enter_play(&g);
                assert(g.scene==PLAY && g.stage==stage && g.timed==timed);
                /* Detect stalls independently of the stage clock. Some Shark
                   Reef routes still make steady progress after three minutes. */
                int idle=0;
                while(g.scene==PLAY && idle<180*HZ){
                    int food=g.food,caught=g.caught;
                    game_step(&g,chase(&g));
                    idle=g.food>food||g.caught>caught?0:idle+1;
                }
                for(int k=0;(g.scene==FLEE||g.scene==MERMAID||g.scene==CLEARING) && k<30*HZ;k++)
                    game_step(&g,(Pad){0});
                while(award_notice(&g)>=0){
                    unsigned bit=1u<<award_notice(&g);
                    assert((g.awards.mask&bit) && !(announced&bit));
                    announced|=bit;
                    Scene before=g.scene;
                    game_step(&g,(Pad){.press=ACCEPT});
                    assert(g.scene==before && !(g.newAwards&bit));
                }
                if(g.scene==SAVER)game_step(&g,(Pad){.press=ACCEPT});
                if(g.scene==CLEARED)break;
                if(g.scene!=LOST || timed)break;
                retries++;
            }
            printf("%s %02d %-27s %6.1fs  food %4d/%d  caught %3d  retries %d\n",
                   timed?"Timed":"Story",stage,g.level->title,g.ticks/30.f,g.food,g.level->goal,g.caught,trial);
            if(g.scene!=CLEARED)return 2;
            if(g.level->bonus && g.caught==g.level->goal)bonusClear++;
            if(stage<STAGES)assert(g.unlocked[timed]==(unsigned)stage+1);
        }
        game_step(&g,(Pad){.press=ACCEPT});
        assert(g.scene==DONE);
        assert(announced==g.awards.mask && (announced&(1u<<ACH_ORVILLE)));
        assert(!!(announced&(1u<<ACH_TIMED))==timed);
        printf("PASS: %s 40 stages, %d retries, %d/10 bonus targets collected in full\n",
               timed?"Time Attack":"Adventure",retries,bonusClear);
    }
    return 0;
}
