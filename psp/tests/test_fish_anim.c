/* Exercise both the simulation timer and the display-side atlas selection. */
#include "../src/game.c"
#include "art.h"
#include <assert.h>
#include <stdio.h>

static const FishPose *expected;
static int calls;
static void image(Frame frame,float x,float y,float scale,int dir,unsigned color){
    assert(expected && memcmp(&frame,&expected->art,sizeof frame)==0);
    assert(frame.page>=0 && frame.page<ART_PAGES && frame.w>0 && frame.h>0);
    assert(frame.x>=2 && frame.y>=2 && frame.x+frame.w<=510 && frame.y+frame.h<=510);
    assert(x==233 && y==94 && dir==-1 && color==0x7f00ffffu);
    assert(scale==expected->scale*.5f);
    calls++;
}
#include "fish_anim.h"

static void sequence(int sprite,int skin,int player){
    const FishActions *a=&ART_FISH_ACTIONS[skin?SPR_COUNT+skin:sprite];
    int frames=sprite==SPR_MINNOW?7:5;
    int idles=sprite==SPR_ANGEL||sprite==SPR_LION?6:
              sprite==SPR_ANGLER||sprite==SPR_ORCA||sprite==SPR_PUFFER?7:0;
    assert(a->turns==frames && a->idles==idles);
    int timer=fish_turn(0,1,-1,sprite,player);
    int span=player?3:frames*3;
    for(int t=0;t<span;t++){
        int current=player?3+t*20/HZ:t*10/HZ;
        expected=&ART_FISH_POSES[a->turn+current];
        assert(draw_fish_action(sprite,skin,timer,1,t,233,94,.5f,-1,0x7f00ffffu));
        timer=fish_turn(timer,-1,-1,sprite,player);
    }
    assert(!timer && !draw_fish_action(sprite,skin,0,0,0,0,0,1,1,0));
    for(int t=0;t<2*HZ;t++){
        expected=idles?&ART_FISH_POSES[a->idle+(t*8/HZ)%idles]:NULL;
        assert(draw_fish_action(sprite,skin,0,1,t,233,94,.5f,-1,0x7f00ffffu)==!!idles);
    }
}

int main(void){
    assert(levels_load("dist/FeedingFrenzy/levels.bin"));
    for(int sprite=0;sprite<=SPR_TUNA;sprite++)sequence(sprite,0,0);
    for(int n=1;n<=STAGES;n++){
        const Stage *s=stage_at(n);
        sequence(s->sprite,0,1);
        for(int i=0;i<s->count;i++){
            int sprite=s->groups[i].sprite,skin=ART_SKIN[n-1][i];
            if(sprite<=SPR_TUNA)sequence(sprite,skin,0);
            else assert(!draw_fish_action(sprite,skin,1,1,0,0,0,1,1,0));
        }
    }
    Game g;
    game_init(&g,1);
    begin_stage(&g,1,0);
    g.player.vx=-60;
    game_step(&g,(Pad){0});
    assert(g.turn==10 && g.player.facing==-1);
    game_step(&g,(Pad){.press=START});
    game_step(&g,(Pad){0});
    assert(g.scene==PAUSE && g.turn==10);
    game_step(&g,(Pad){.press=BACK});
    for(int t=0;t<3;t++)game_step(&g,(Pad){0});
    assert(!g.turn);
    g.player.vx=60;g.bite=4;
    game_step(&g,(Pad){0});
    assert(g.bite==3 && !g.turn && g.player.facing==1);
    g.scene=FLEE;
    g.fish[0]=(Fish){.active=1,.group=0,.pos=body(620,180,-1)};
    game_step(&g,(Pad){0});
    assert(g.fish[0].turn==1 && g.fish[0].pos.facing==1);
    /* A stage 9 Ability pull reverses the fish on screen without changing
       its original route. Keep the in-progress cycle across pause and ice. */
    begin_stage(&g,9,0);
    Fish *f=&g.fish[0];
    *f=(Fish){.active=1,.group=0,.pos=body(g.player.x+210,g.player.y+36,1),.cruise=90};
    f->pos.vx=90;
    game_step(&g,(Pad){.press=SPECIAL});
    assert(g.scene==PLAY && g.special && f->pos.vx< -15 && f->pos.facing==1);
    assert(f->swimFacing==-1 && f->turn==1);
    game_step(&g,(Pad){.press=START});game_step(&g,(Pad){0});
    assert(g.scene==PAUSE && f->turn==1);
    game_step(&g,(Pad){.press=BACK});
    g.frozen=2;game_step(&g,(Pad){0});assert(f->turn==1);
    game_step(&g,(Pad){0});assert(f->turn==2);
    swim_pose(f,SPR_ANGEL,15);assert(f->swimFacing==-1 && f->turn==3);
    swim_pose(f,SPR_ANGEL,16);assert(f->swimFacing==1 && f->turn==1);
    swim_pose(f,SPR_ANGEL,-15);assert(f->swimFacing==1 && f->turn==2);
    g.scene=FLEE;game_step(&g,(Pad){0});
    assert(f->swimFacing==1 && f->turn==3);
    printf("PASS: 13 turn and five idle sequences, campaign skins, live reversals, freeze, pause and bite priority (%d draws)\n",calls);
}
