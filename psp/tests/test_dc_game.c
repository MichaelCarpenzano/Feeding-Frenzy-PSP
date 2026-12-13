/* Host-only Director's Cut integration. Run from psp/ with one converted
   .ffdlc path. Uses scripted meals and a fresh save in memory. */
#include "../src/game.c"
#include "session.h"
#include "savedata.h"
#include "challenge_map.h"
#include <stdio.h>
#include <stdlib.h>

static Game g;
static Profile base;
static unsigned best[2];
static const unsigned base_progress[2]={11,5},base_best[2]={9876,5678};
static const Awards base_awards={47,2,3,0};

#define CHECK(expr) do { if(!(expr)){ \
    fprintf(stderr,"%s:%d stage=%d mode=%d timed=%d scene=%d tier=%d food=%d: %s\n", \
            __func__,__LINE__,g.stage,stage_mode(&g),g.timed,g.scene,g.tier,g.food,#expr); \
    exit(EXIT_FAILURE); \
} } while(0)

static void step(unsigned key){
    Scene before=g.scene;
    game_step(&g,(Pad){.press=key});
    if(before!=g.scene)CHECK(save_transition(&g,before,best));
    CHECK(!g.newAwards);
}

static void boot(void){
    game_init(&g,4647);
    g.directorsCutInstalled=1;
    session_load(&g,&base,best);
    CHECK(g.scene==TITLE && !g.expanded && g.menu==0);
    CHECK(g.profile==&base && g.otherProfile && g.foodBank==321);
    CHECK(!memcmp(base_progress,g.unlocked,sizeof base_progress));
    CHECK(!memcmp(base_best,best,sizeof base_best));
}

static void base_unchanged(void){
    Profile saved;
    Awards awards;
    unsigned pair[2];
    profile_read(&saved);
    CHECK(saved.foodBank==321 && !strcmp(saved.defaultName,"ORIGINAL"));
    CHECK(!memcmp(&saved,&base,sizeof base));
    progress_read(pair);CHECK(!memcmp(pair,base_progress,sizeof pair));
    records_read(pair);CHECK(!memcmp(pair,base_best,sizeof pair));
    awards_read(&awards);CHECK(!memcmp(&awards,&base_awards,sizeof awards));
}

static void open_addon(int timed){
    boot();
    if(timed)step(NEXT);
    step(CHANGE);
    CHECK(g.menu==7+timed && g.timed==timed && !g.expanded);
    step(ACCEPT);
    CHECK(g.expanded && g.profile!=&base && g.otherProfile==&base);
    CHECK(stage_count(&g)==80 && !stage_at(81));
}

/* Supply the selected group to the game's real scoring, growth and pickup
   handlers. Check tier gates, finite supplies and availability before each bite. */
static void meal(int index){
    const Stage *s=g.level;
    const Group *a=&s->groups[index];
    Fish *f=&g.fish[0];
    *f=(Fish){.group=index,.active=1,.shellPhase=OPEN,.pearl=PEARL,.pos=g.player};
    CHECK(g.scene==PLAY);
    CHECK(a->cap[g.tier] || a->fixed[0][0]);
    CHECK(!a->limited || g.taken[index]<a->pool);
    int taken=g.taken[index];
    if(a->kind!=POWERUP){
        /* Center the prey's collision box at the mouth, including the
           point-sized mouth in the J.D. and Orville challenge templates. */
        float k=scale_of_player(&g);
        f->pos.x+=(s->halfWidth-(s->hot[0]+s->hot[2])*.5f)*k*g.player.facing;
        f->pos.y+=(s->hot[1]+s->hot[3])*.5f*k;
        f->pos.x-=(shell(a->kind)?2.5f:f->pos.facing*a->bodyX)*a->scale;
        f->pos.y-=(shell(a->kind)?16.5f:a->bodyY)*a->scale;
    }
    if(g.stage==47 && a->kind!=POWERUP && !shell(a->kind)){
        g.special=0;
        contact(&g,f,a);
        CHECK(!g.pending && f->active && g.taken[index]==taken);
        g.special=10;
    }
    CHECK(edible(&g,f));
    contact(&g,f,a);
    if(a->kind!=POWERUP){
        CHECK(g.pending==1 && g.biteWait==2*s->finishFrame);
        swallow(&g);
    }
    CHECK(g.taken[index]==taken+1);
}

static void growth(void){
    const Stage *s=g.level;
    int boss=0;
    for(int bites=0;g.scene==PLAY && bites<5000;bites++){
        int pick=-1;
        for(int j=0;j<s->count;j++){
            const Group *a=&s->groups[j];
            if(a->food<=0 || !a->cap[g.tier] || !can_eat_group(&g,a))continue;
            if(a->limited && g.taken[j]>=a->pool)continue;
            if(a->kind==BOSS){pick=j;break;}
            if(pick<0 || s->groups[pick].limited>a->limited ||
               (s->groups[pick].limited==a->limited && a->food>s->groups[pick].food))pick=j;
        }
        CHECK(pick>=0);
        if(s->groups[pick].kind==BOSS){
            CHECK(g.tier==2 && s->finale);
            boss++;
        }
        int tier=g.tier;
        meal(pick);
        if(g.tier!=tier){
            int late=0;
            for(int j=0;j<s->count;j++){
                const Group *a=&s->groups[j];
                if(a->cap[tier]||!a->cap[g.tier])continue;
                CHECK(g.spawn[j]>=a->delayMin[g.tier] && g.spawn[j]<=a->delayMax[g.tier]);
                if(g.spawn[j]>=15*HZ)late++;
            }
            if(g.stage==56 && g.tier==2)CHECK(late>20);
        }
        if(stage_mode(&g)==DC_TICKETS && g.food>=s->goal){
            CHECK(g.scene==PLAY && g.tier==2);
            return;
        }
    }
    CHECK(g.scene!=PLAY && !!boss==s->finale);
}

/* Keep the real stage's oyster placements. Check a player cannot take a
   pearl directly, then guide a predator over each opened shell. */
static void pearl_challenge(void){
    const Stage *s=g.level;
    unsigned oysters=0;
    int predator=-1;
    for(int j=0;j<s->count;j++)
        if(s->groups[j].sprite==SPR_SHARK && !can_eat_group(&g,&s->groups[j]))predator=j;
    CHECK(predator>=0);
    Fish *shark=NULL;
    for(int i=0;i<MAX_FISH;i++){
        Fish *f=&g.fish[i];
        if(f->active && shell(s->groups[f->group].kind))continue;
        f->active=0;
        shark=f;
    }
    CHECK(shark!=NULL);
    for(int i=0;i<MAX_FISH;i++){
        Fish *f=&g.fish[i];
        if(!f->active)continue;
        const Group *a=&s->groups[f->group];
        if(!shell(a->kind))continue;
        CHECK(f->pearl==PEARL && a->limited && !a->fixed[f->wave][2]);
        float k=scale_of_player(&g);
        float x=f->pos.x+2.5f*a->scale;
        float y=f->pos.y+16.5f*a->scale;
        int facing=x<s->width*.5f?-1:1;
        g.player=body(x-facing*s->halfWidth*k,y,facing);
        CHECK(g.player.x>=(s->rx+8)*k && g.player.x<=s->width-(s->rx+8)*k);
        CHECK(g.player.y>=s->ry*k && g.player.y<=s->height-s->ry*k);
        f->shellPhase=OPEN;
        contact(&g,f,a);
        CHECK(!g.pending && f->pearl==PEARL);
        g.player=body(s->width*.5f,s->height*.5f,1);
        *shark=(Fish){.group=predator,.active=1,.pos=body(x,y,1)};
        oyster_contact(&g,f,a);
        CHECK(f->pearl==NO_PRIZE && !g.pending);
        shark->active=0;
        oysters++;
        CHECK(g.pearls==(int)oysters);
    }
    CHECK(oysters==19 && g.pearls==19 && g.scene!=PLAY);
}

static void clear_stage(void){
    const Stage *s=g.level;
    int banked=g.banked;
    CHECK(!g.dying && !g.failed);
    for(int i=0;i<s->count;i++){
        const Group *a=&s->groups[i];
        if(a->kind!=POWERUP||a->sprite!=SPR_LIFE)continue;
        Game probe=g;
        if(g.timed){
            for(probe.tier=0;probe.tier<3;probe.tier++)CHECK(!spawn_cap(&probe,a));
            for(int j=0;j<MAX_FISH;j++)CHECK(!g.fish[j].active||g.fish[j].group!=i);
            continue;
        }
        probe.lives=3;
        Fish pickup={.group=i,.active=1,.pos=probe.player};
        contact(&probe,&pickup,a);
        CHECK(!pickup.active && probe.lives==4 && probe.timeLeft==g.timeLeft && probe.banked==banked);
    }
    /* Remove unscripted contacts after exercising spawn/motion during entry. */
    if(g.stage!=67)memset(g.fish,0,sizeof g.fish);
    switch(stage_mode(&g)){
    case DC_TIMED_BONUS:{
        Game fatal=g;
        fatal.invuln=fatal.fury=fatal.grow=fatal.shield=0;
        hurt(&fatal);
        CHECK(fatal.scene==CLEARING && !fatal.failed && fatal.lives==g.lives && !fatal.dying);
        for(int j=0;j<s->count;j++){
            const Group *a=&s->groups[j];
            if(a->limited)while(g.taken[j]<a->pool)meal(j);
        }
        CHECK(g.caught==s->goal);
        if(g.scene==PLAY)step(0);
        CHECK(g.scene==CLEARING && !g.failed);
        break;
    }
    case DC_SURVIVAL:{
        /* A death resets this stage's timer. Time Attack retains its bank. */
        g.invuln=g.stun=g.fury=g.grow=g.shield=0;
        g.timeLeft=1;
        hurt(&g);
        CHECK(g.dying && g.scene==PLAY);
        for(int n=0;n<3*HZ && g.dying;n++)step(0);
        CHECK(g.scene==PLAY && g.timeLeft==s->seconds*HZ && g.banked==banked);
        for(int n=0;n<3*HZ && g.entering;n++)step(0);
        CHECK(g.scene==PLAY && !g.entering && g.timeLeft==s->seconds*HZ);
        g.timeLeft=1;
        step(0);
        CHECK(g.scene!=PLAY && !g.failed);
        break;
    }
    case DC_TICKETS:{
        /* Ticket Frenzy has no countdown. It can start with zero on the
           round clock and must not end before a fatal contact. */
        CHECK(!g.timeLeft && ticket_count(&g)==0);
        step(0);CHECK(g.scene==PLAY && !g.timeLeft);
        growth();
        int ticket=0;
        while(ticket<s->count && s->groups[ticket].sprite!=SPR_LIFE)ticket++;
        CHECK(ticket<s->count && g.scene==PLAY);
        if(g.timed){
            CHECK(!spawn_cap(&g,&s->groups[ticket]) && !ticket_count(&g));
        }else{
            g.lives=3;
            meal(ticket);
            CHECK(g.lives==4 && ticket_count(&g)==1 && g.banked==banked);
        }
        g.invuln=g.stun=g.fury=g.grow=g.shield=0;
        hurt(&g);
        CHECK(g.scene!=PLAY && !g.failed);
        break;
    }
    case DC_CHALLENGE:
        if(g.stage==67){
            pearl_challenge();
            break;
        }
        growth();break;
    case DC_GROWTH:
        growth();break;
    default:CHECK(0);
    }
    int mermaid=0;
    for(int n=0;n<40*HZ && (g.scene==FLEE || g.scene==MERMAID || g.scene==CLEARING);n++){
        if(g.scene==MERMAID)mermaid=1;
        step(0);
    }
    CHECK(mermaid==(!g.timed&&!g.deaths&&(stage_mode(&g)==DC_GROWTH||stage_mode(&g)==DC_CHALLENGE)));
    if(g.scene==SAVER)step(ACCEPT);
    CHECK(g.scene==CLEARED && !g.failed);
    if(g.timed && (stage_mode(&g)==DC_SURVIVAL || stage_mode(&g)==DC_TICKETS))
        CHECK(g.timeLeft==banked);
}

static void campaign(int timed){
    open_addon(timed);
    unsigned counts[5]={0};
    for(int number=1;number<=DC_STAGES;number++){
        CHECK(g.scene==MAP && g.selected==number);
        for(int n=0;n<2*HZ && g.scene==MAP;n++)step(0);
        CHECK(g.scene==INTRO && g.stage==number && g.expanded && g.timed==timed);
        const Stage *s=g.level;
        CHECK(s && *s->title && s->count>0 && s->count<=GROUPS);
        if(number==15 || number==22 || number==26 || number==57){
            Game probe=g;
            for(probe.tier=0;probe.tier<3;probe.tier++){
                int total=0;
                for(int j=0;j<s->count;j++){
                    const Group *a=&s->groups[j];
                    int cap=spawn_cap(&probe,a);
                    CHECK(cap<=a->pool && cap<=a->cap[probe.tier]);
                    int hidden=probe.timed&&a->kind==POWERUP&&a->sprite==SPR_LIFE;
                    CHECK(!a->cap[probe.tier]||cap>0||hidden);
                    total+=cap;
                }
                CHECK(total<=MAX_FISH);
            }
        }
        CHECK(stage_mode(&g)>=DC_GROWTH && stage_mode(&g)<=DC_SURVIVAL);
        counts[stage_mode(&g)]++;
        if(stage_mode(&g)==DC_CHALLENGE){
            /* The illustrated start marker is the only selectable item.
               Moving the pad must never focus an invisible End Game. */
            const unsigned directions[]={NEXT,PREV,UP,CHANGE};
            CHECK(g.mapTicks==0);
            Game scrolling=g;
            for(int k=0;k<2*HZ;k++){
                game_step(&scrolling,(Pad){.x=(k&1)?1:-1,.y=(k&2)?1:-1,.press=directions[k%4]});
                ChallengeView moving=challenge_view(&scrolling,.5f);
                CHECK(scrolling.mapTicks==(k<HZ?k+1:HZ));
                CHECK(!scrolling.choice && !scrolling.sounds && scrolling.scene==INTRO);
                CHECK(scrolling.selected==number && scrolling.stage==number);
                Game automatic=g;automatic.mapTicks=k+1;
                ChallengeView expected=challenge_view(&automatic,.5f);
                CHECK(moving.left==expected.left && moving.top==expected.top);
            }
            game_step(&scrolling,(Pad){.press=GUIDE});
            CHECK(scrolling.scene==CONTROLS);
            game_step(&scrolling,(Pad){.press=BACK});
            CHECK(scrolling.scene==INTRO && scrolling.mapTicks==HZ);
            for(int d=0;d<4;d++){
                step(directions[d]);
                CHECK(g.scene==INTRO && g.choice==0 && g.stage==number && !g.sounds);
            }
            Game probe=g;
            game_step(&probe,(Pad){.press=NEXT|ACCEPT});
            CHECK(probe.scene==PLAY && probe.stage==number);
            probe=g;
            probe.score=100000000;
            game_step(&probe,(Pad){.press=BACK});
            CHECK(probe.scene==ENTRY && probe.expanded && probe.scorePage==timed);
        }
        CHECK(s->finale==(number==66 || number==76 || number==80));
        if(number==1)CHECK(ability_kind(&g)==DC_NONE);
        if(number==10)CHECK(ability_kind(&g)==DC_STING);
        if(number==20)CHECK(ability_kind(&g)==DC_INFLATE);
        if(number==29)CHECK(ability_kind(&g)==DC_LURE);
        if(number==38 || number>=78)CHECK(ability_kind(&g)==DC_PULL);
        step(ACCEPT);CHECK(g.scene==PLAY);
        step(START);CHECK(g.scene==PAUSE);
        step(START);CHECK(g.scene==PLAY);
        for(int n=0;n<HZ;n++)step(0);
        CHECK(g.scene==PLAY && isfinite(g.player.x) && isfinite(g.player.y));
        clear_stage();
        CHECK(g.unlocked[timed]==(unsigned)(number==80?80:number+1));
        CHECK(g.directorsCutInstalled && g.expanded && g.profile!=&base);
        step(ACCEPT);
    }
    CHECK(g.scene==DONE && g.stage==80 && g.expanded);
    CHECK(counts[0]==50 && counts[1]==13 && counts[2]==9 && counts[3]==5 && counts[4]==3);
    step(ACCEPT);CHECK(g.scene==ENTRY);
    strcpy(g.playerName,timed?"DC TIMED":"DC STORY");
    step(ACCEPT);CHECK(g.scene==SCORES && g.expanded);
    Profile saved;unsigned pair[2];
    dc_profile_read(&saved);dc_progress_read(pair);
    CHECK(!strcmp(saved.table[timed][0].name,g.playerName));
    CHECK(saved.table[timed][0].score==(unsigned)g.score && saved.foodBank>0);
    CHECK(pair[0]==80 && pair[1]==(timed?80u:1u));
    step(BACK);
    CHECK(g.scene==TITLE && !g.expanded && g.profile==&base && g.foodBank==321);
    CHECK(!stage_at(41));
    base_unchanged();
    printf("PASS: Director's Cut %s, 80 scripted clears, map, pause, results and saves\n",
           timed?"Time Attack":"Adventure");
}

int main(int argc,char **argv){
    CHECK(argc==2);
    CHECK(levels_load("dist/FeedingFrenzy/levels.bin"));
    CHECK(dlc_load(argv[1]));
    records_reset();
    profile_defaults(&base);
    strcpy(base.defaultName,"ORIGINAL");base.foodBank=321;
    CHECK(profile_write(&base) && records_write(base_best));
    CHECK(progress_write(base_progress) && awards_write(&base_awards));
    campaign(0);campaign(1);
    /* Circle on a freshly selected challenge returns to the main menu,
       leaving both campaign profiles and the completed campaign intact. */
    open_addon(0);
    CHECK(g.scene==SELECT_STAGE);
    g.selected=9;step(ACCEPT);
    CHECK(g.scene==MAP);
    for(int n=0;n<2*HZ && g.scene==MAP;n++)step(0);
    CHECK(g.scene==INTRO && g.stage==9 && stage_mode(&g)==DC_CHALLENGE && !g.score);
    step(BACK);
    CHECK(g.scene==TITLE && !g.expanded && g.menu==7 && g.profile==&base);
    base_unchanged();
    open_addon(0);
    CHECK(g.scene==SELECT_STAGE && g.selected==80 && g.unlocked[1]==80);
    step(PREV);CHECK(g.selected==79);
    step(BACK);CHECK(g.scene==TITLE && !g.expanded && g.menu==7);
    step(UP);CHECK(g.menu==0);
    step(ACCEPT);CHECK(g.scene==SELECT_STAGE && g.selected==11);
    step(BACK);CHECK(g.scene==TITLE);
    base_unchanged();
    puts("PASS: expansion reload, base profile, records, awards and unlock isolation");
    return 0;
}
