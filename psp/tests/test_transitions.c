/* Host GU capture. Link with the same sources and flags as test_render.c. */
#include <assert.h>
#include "../src/render.c"

typedef struct {Vertex v[2];int page,clip;unsigned color;} Draw;
static Draw draw,reference[1024];
static int recording,expected,count,backdrop,opacity,danger;
static float playerX;
static Frame player;
static int uses(Frame r){
    return active==r.page && draw.v->u==r.x && draw.v->v==r.y;
}
void sceGuScissor(int x,int y,int w,int h){
    assert(!x && w==480 && y+h==272);
    draw.clip=y;
}
void *sceGuGetMemory(int size){assert(size==(int)sizeof draw.v);return draw.v;}
int sceGuStart(int mode,void *commands){assert(mode==GU_DIRECT && commands);return 0;}
void sceGuClear(int flags){assert(flags==GU_COLOR_BUFFER_BIT);}
void sceGuEnable(int state){(void)state;}
void sceGuDisable(int state){(void)state;}
void sceGuColor(unsigned color){(void)color;}
int sceGuFinish(void){return 0;}
int sceGuSync(int mode,int what){assert(!mode && !what);return 0;}
int sceDisplayWaitVblankStart(void){return 0;}
void *sceGuSwapBuffers(void){return NULL;}
void sceGuTexImage(int level,int w,int h,int stride,const void *data){
    assert(!level && w==512 && h==512 && stride==512 && data);
}
void sceGuDrawArray(int prim,int type,int n,const void *indices,const void *data){
    assert(prim==GU_SPRITES && (type&GU_TRANSFORM_2D) && n==2 && !indices && data==draw.v);
    draw.color=last_color;draw.page=active;
    if(recording){
        assert(count<1024);
        if(uses(ART_BUBBLE))assert(draw.clip==HUD_H);
        reference[count]=draw;
    }else if(count<expected)assert(!memcmp(&draw,reference+count,sizeof draw));
    count++;
    if(uses(ART_DANGER))danger=(int)((draw.v[0].x+draw.v[1].x)*.5f);
    if(uses(player))playerX=draw.v[0].x;
    Frame r=ART_PLAIN_BG;
    if(active==r.page && draw.v->v==r.y && draw.v->u==r.x+backdrop){
        assert(draw.v->x==backdrop && !draw.v->y && draw.v[1].y==272);
        backdrop=(int)draw.v[1].x;
        opacity=last_color>>24;
    }
}
static void frame(Game *g,float f){
    Game old=*g;
    count=backdrop=opacity=0;
    render_frame(g,f,(unsigned[]){0,0},0,0);
    assert(count>=expected && !draw.clip && !memcmp(g,&old,sizeof old));
}
static void pause_cycle(Game *g){
    Scene scene=g->scene;
    recording=1;frame(g,.73f);recording=0;
    int world=count;
    game_step(g,(Pad){.press=START});
    assert(g->scene==PAUSE);
    expected=world;frame(g,.1f);frame(g,.9f);
    game_step(g,(Pad){.press=GUIDE});
    assert(g->scene==CONTROLS);
    expected=0;frame(g,.7f);
    game_step(g,(Pad){.press=BACK});
    expected=world;frame(g,.2f);
    game_step(g,(Pad){.press=START});
    assert(g->scene==scene);
    frame(g,.01f);
    assert(count==world);
    expected=0;
}
static void water(void){
    Game g;game_init(&g,402);
    g.ticks=12;g.scene=PLAY;g.noticeTicks=10;g.notice="EXTRA LIFE!";
    g.player.oldx=200;g.player.x=330;g.player.vx=70;
    g.oldcam=50;g.camera=90;
    g.shield=1;g.special=1;g.frenzyMult=2;g.frenzyTick=10;
    g.chompCount=1;g.chomps[0]=(Chomp){300,200,.3f,10,0};
    pause_cycle(&g);
    g.scene=FLEE;pause_cycle(&g);
    g.scene=MERMAID;g.mermaidActive=1;g.mermaidTime=20;
    g.mermaid=(Body){.x=150,.oldx=170,.y=220,.facing=-1};
    pause_cycle(&g);
    g.scene=CLEARING;g.clearTimer=70;g.mermaidActive=0;pause_cycle(&g);
    g.clearTimer=2;pause_cycle(&g);
    assert(backdrop==480 && opacity>127 && opacity<255);
    g.timed=1;g.timeLeft=0;g.oldcam=g.camera;g.ticks++;
    const Animation *a=&ART_SPRITES[g.level->sprite];
    player=a->frames[(g.ticks/2)%a->count];
    frame(&g,0);float x=playerX;
    frame(&g,.85f);assert(x>0 && playerX==x);
    Stage s=*g.level;s.groups[0].kind=TAIL;g.level=&s;
    g.fish[0]=(Fish){.active=1,.pos={.y=g.camera,.facing=1}};
    classic_warnings(&g);assert(danger==14);
    danger=0;g.fish[0].pos.facing=-1;
    classic_warnings(&g);assert(!danger);
    g.fish[0].pos.x=WIDTH;classic_warnings(&g);assert(danger==466);
    danger=0;g.fish[0].pos.facing=1;
    classic_warnings(&g);assert(!danger);
}
static void travel(void){
    MapCamera cam={0};
    map_view(&cam,2,0,0,1);map_view(&cam,3,0,1,1);
    MapView a=map_view(&cam,3,0,4.99f,1);
    MapView b=map_view(&cam,4,0,5,1);
    MapView c=map_view(&cam,4,0,5.01f,1);
    assert(b.y>a.y && c.y>b.y && fabsf((b.y-a.y)-(c.y-b.y))<.001f);
    MapView confirmed=map_view(&cam,4,0,5.01f,0);
    assert(confirmed.x==c.x && confirmed.y==c.y);
    assert(map_view(&cam,4,0,14,0).y==ART_MAP_POS[3][1]);
    map_view(&cam,40,0,0,1);map_view(&cam,1,0,1,1);
    assert(cam.duration==18);
    for(int i=1;i<=36;i++){
        MapView v=map_view(&cam,1,0,1+i*.5f,1);
        assert(v.left>=0 && v.left<=240 && v.top>=0 && v.top<=268);
    }
    /* The clock restarted, and the first displayed frame arrives late. */
    MapView mid=map_view(&cam,2,1,11,0);
    assert(mid.y==(ART_MAP_POS[0][1]+ART_MAP_POS[1][1])*.5f);
    assert(map_view(&cam,2,1,0,0).y==ART_MAP_POS[0][1]);
    Game g;game_init(&g,892);
    g.scene=MAP;g.selected=2;g.mapFrom=1;
    g.mapTicks=g.menuTicks=26;frame(&g,0);assert(!backdrop);
    g.mapTicks=g.menuTicks=28;frame(&g,0);assert(backdrop==480 && opacity==127);
    game_step(&g,(Pad){0});game_step(&g,(Pad){0});frame(&g,.1f);
    assert(g.scene==INTRO && !map_camera.target && backdrop==480 && opacity==255);
}
int main(void){
    assert(levels_load("dist/FeedingFrenzy/levels.bin"));
    water();travel();
    puts("PASS: map retargets and resets, reef handoffs, pause and resume in four scenes, timeout and warning edges");
    return 0;
}
