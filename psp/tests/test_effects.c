/* Link like test_render.c. Check the actual quads and the read-only tally. */
#include <assert.h>
#include "../src/render.c"

static Vertex v[2];
static int clip,burst,words,greens,reds,sparks;
static float wordY,sparkY;
int sceGuStart(int mode,void *commands){assert(mode==GU_DIRECT && commands);return 0;}
void sceGuClear(int flags){assert(flags==GU_COLOR_BUFFER_BIT);}
int sceGuFinish(void){return 0;}
int sceGuSync(int mode,int what){assert(!mode && !what);return 0;}
int sceDisplayWaitVblankStart(void){return 0;}
void *sceGuSwapBuffers(void){return NULL;}
void sceGuScissor(int x,int y,int w,int h){
    assert(!x && w==480 && y+h==272);
    clip=y;
}
void *sceGuGetMemory(int size){assert(size==(int)sizeof v);return v;}
void sceGuEnable(int state){(void)state;}
void sceGuDisable(int state){(void)state;}
void sceGuColor(unsigned color){(void)color;}
void sceGuTexImage(int level,int w,int h,int stride,const void *data){
    assert(!level && w==512 && h==512 && stride==512 && data);
}
void sceGuDrawArray(int prim,int type,int count,const void *indices,const void *data){
    assert(prim==GU_SPRITES && (type&GU_TRANSFORM_2D) && count==2 && !indices && data==v);
    for(int i=0;i<4;i++){
        Frame f=ART_SPARKLE[i];
        if(active==f.page && v[0].u==f.x && v[0].v==f.y){
            assert(v[0].x>100 && v[1].x<380 && (last_color>>24)>=178);
            sparkY+=v[0].y;
            sparks++;
            return;
        }
    }
    if(active==ART_LEVEL_BURST.page && v[0].u==ART_LEVEL_BURST.x && v[0].v==ART_LEVEL_BURST.y){
        assert(clip==HUD_H);
        burst++;
    }else if(active==ART_CHOMP[3].page && v[0].u==ART_CHOMP[3].x && v[0].v==ART_CHOMP[3].y){
        words++;
    }else{
        assert(v[0].x>=0 && v[1].x<480 && v[0].y>=HUD_H && v[1].y<=272);
        if((last_color&0xffffff)==RGBA(10,217,0,0))greens++;
        if((last_color&0xffffff)==RGBA(255,26,9,0))reds++;
        wordY=v[0].y;
    }
}

static void check_fireworks(void){
    fireworks(-1);fireworks(8*HZ);
    assert(!sparks);
    fireworks(.5f*HZ);
    assert(sparks==21);
    float y=sparkY;
    sparks=0;sparkY=0;
    fireworks(.5f*HZ);
    assert(sparks==21 && y==sparkY);
    sparks=0;
    fireworks(5.5f*HZ);
    assert(sparks>0 && sparks<=100);
}

static void check_rewards(void){
    Game g={.scene=PLAY,.levelUpTick=1,.levelUpX=400,.levelUpY=220};
    reward_effects(&g,0);
    assert(burst==1 && greens==8 && !clip);
    g.ticks=12;
    reward_effects(&g,0);
    assert(burst==1 && greens==16 && !clip);
    g.ticks=HZ;
    reward_effects(&g,0);
    assert(greens==16);
    g.frenzyMult=2;g.frenzyTick=g.ticks+1;
    reward_effects(&g,0);
    assert(greens==30 && !reds);
    g.frenzyMult=3;g.scene=PAUSE;g.ticks+=8;
    reward_effects(&g,.1f);
    float y=wordY;
    reward_effects(&g,.95f);
    assert(reds==26 && y==wordY);
    g.ticks+=16;g.scene=PLAY;
    reward_effects(&g,0);
    assert(reds==26);
    for(int cols=0;cols<=5;cols++){
        assert(tally_x(cols,0)+tally_x(cols,cols)==480);
        for(int i=1;i<=cols;i++)assert(tally_x(cols,i)-tally_x(cols,i-1)>=40);
    }
    tally_chomp(-1,tally_x(4,0));tally_chomp(0,tally_x(4,0));
    tally_chomp(12,tally_x(4,4));tally_chomp(13,tally_x(4,4));
    assert(words==2);
    g.frenzyTick=0;
    for(int side=0;side<2;side++){
        g.levelUpX=side?WIDTH:0;
        g.levelUpY=0;
        for(g.ticks=0;g.ticks<HZ;g.ticks++)reward_effects(&g,.7f);
        assert(!clip);
    }
}

static void check_results(void){
    Game g={.stage=1,.level=stage_at(1),.foodBank=530,.foodCaught=30,.stars=3,
            .taken={12,8,5},.seed=555,.score=800,.scene=CLEARED};
    ResultTally a=result_tally(&g);
    assert(a.columns==3 && a.bank==500 && a.count[0]<0 && !a.rank);
    for(int i=0;i<=3;i++){
        g.menuTicks=18+15*i;
        assert(results_sound(&g)==SND_BITE);
        assert(result_tally(&g).count[i]==(i==3?g.stars:g.taken[i]));
    }
    g.menuTicks=83;
    a=result_tally(&g);
    assert(a.bank==510 && a.count[0]==2 && a.cue==SND_HOVER);
    g.menuTicks=360;
    a=result_tally(&g);
    assert(a.bank==530 && a.rank && a.fact>12 && a.count[0]==12);
    g.timed=1;g.timeLeft=53*HZ;
    a=result_tally(&g);
    assert(a.clock==g.timeLeft && !a.rank && a.fact>12 && a.count[1]==8);
    assert(g.foodBank==530 && g.score==800 && g.seed==555);

    g.stage=2;g.level=stage_at(2);g.caught=g.level->goal;
    g.banked=50*HZ;g.timeLeft=g.banked+3*HZ;g.bonusPoints=150;
    int previous=0;
    for(g.menuTicks=0;g.menuTicks<300;g.menuTicks++){
        a=result_tally(&g);
        assert(a.percent>=previous && a.percent<=100);
        previous=a.percent;
        assert(a.score+a.bonus+50*a.seconds==g.score);
    }
    assert(a.percent==100 && a.clock==g.timeLeft && !a.bonus && a.score==800);
    g.timed=0;g.caught=1;g.timeLeft=g.banked=g.bonusPoints=0;
    a=result_tally(&g);
    assert(a.percent==100/g.level->goal && a.bank==530 && a.score==800);

    /* Every normal stage must settle on the committed food total and
       restore the same species counts as the growth HUD. */
    for(g.stage=1;g.stage<=STAGES;g.stage++){
        g.level=stage_at(g.stage);
        if(g.level->bonus)continue;
        g.menuTicks=1000;
        a=result_tally(&g);
        assert(a.columns>=1 && a.columns<=4 && a.bank==530 && a.rank);
        for(int i=0;i<a.columns;i++)assert(a.count[i]==portrait_count(&g,ART_PREY[g.stage-1][i]));
        assert(a.count[a.columns]==g.stars);
    }
}

int main(void){
    assert(levels_load("dist/FeedingFrenzy/levels.bin"));
    check_rewards();check_results();check_fireworks();
    puts("PASS: growth burst, frenzy splats, pause, results reveals, sounds, bonus transfers and fireworks");
    return 0;
}
