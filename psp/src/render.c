#include "render.h"
#include "challenge_map.h"
#include "art.h"
#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspgu.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define RGBA(r,g,b,a) ((unsigned)(r)|((unsigned)(g)<<8)|((unsigned)(b)<<16)|((unsigned)(a)<<24))
#define WHITE 0xffffffffu
#define INK RGBA(3,23,49,255)
#define MINT RGBA(119,247,226,255)
#define GOLD RGBA(255,221,99,255)
#define CORAL RGBA(255,126,105,255)
#define LINE RGBA(106,223,240,185)
#define SEA RGBA(5,48,82,238)
#define PANEL RGBA(3,27,57,236)
#define SHADOW RGBA(0,10,30,155)
#define ALIGN16 __attribute__((aligned(16)))
typedef struct { int id; float x,y,sx,sy; } Prop;
/* pack_ui.py reuses the padding after each original FFT3 paragraph. */
typedef struct { char body[320],tip[112],banner[80]; } WinCopy;
_Static_assert(sizeof(WinCopy)==512,"FFT3 win record");
static struct {
    char magic[4],facts[51][256],ranks[21][32],credits[2][256];
    WinCopy won[2];
    char saverName[6][32];
    Prop scenery[7][12];
    unsigned languages;
} copy;
typedef struct {float u,v,x,y,z;} Vertex;
static unsigned int list[65536] ALIGN16;
/* Font page plus two recycled pages for the current expansion stage. */
static unsigned short pages[ART_PAGES+3][512*512] ALIGN16;
static int active;
static unsigned last_color;
static void quad(int,float,float,float,float,float,float,float,float,unsigned);
#include "language.h"
#include "bubble_font.h"
/* Older FFT3 banks have empty rows here. Do not offer a blank overlay. */
static int has_modern_art(void){
    return language>=0 && pages[ART_PAGES][394*512+94]==0xf000 &&
           pages[ART_PAGES][375*512+260]==0xf000 && pages[ART_PAGES][371*512+392]==0xf000;
}

static int read_file(const char *path,void *dst,size_t n){
    FILE *fp=fopen(path,"rb");
    if(!fp)return 0;
    int ok=fread(dst,1,n,fp)==n && fgetc(fp)==EOF && !ferror(fp);
    fclose(fp);
    return ok;
}
static void begin(void){
    sceGuStart(GU_DIRECT,list);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuColor(WHITE);
    active=-1;
    last_color=WHITE;
}
static void end(void){
    sceGuFinish();
    sceGuSync(0,0);
}
int render_init(void){
    if(!read_file("art.bin",pages,ART_PAGES*sizeof pages[0]) ||
       !load_presentation("type.bin"))return 0;
    for(int i=0;i<51;i++)copy.facts[i][255]=0;
    for(int i=0;i<21;i++)copy.ranks[i][31]=0;
    for(int i=0;i<2;i++){
        copy.credits[i][255]=0;
        copy.won[i].body[319]=copy.won[i].tip[111]=copy.won[i].banner[79]=0;
    }
    for(int i=0;i<6;i++)copy.saverName[i][31]=0;
    prepare_bubbles();
    sceKernelDcacheWritebackAll();
    sceGuInit();
    begin();
    sceGuDrawBuffer(GU_PSM_8888,(void*)0,512);
    sceGuDispBuffer(480,272,(void*)(512*272*4),512);
    sceGuOffset(2048-240,2048-136);
    sceGuViewport(2048,2048,480,272);
    sceGuScissor(0,0,480,272);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_CULL_FACE);
    sceGuTexMode(GU_PSM_4444,0,0,0);
    sceGuTexFunc(GU_TFX_MODULATE,GU_TCC_RGBA);
    sceGuTexWrap(GU_CLAMP,GU_CLAMP);
    sceGuTexFilter(GU_LINEAR,GU_LINEAR);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD,GU_SRC_ALPHA,GU_ONE_MINUS_SRC_ALPHA,0,0);
    sceGuClearColor(INK);
    sceGuClear(GU_COLOR_BUFFER_BIT);
    end();
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
    return 1;
}
void render_end(void){sceGuTerm();}

static void quad(int page,float u,float v,float du,float dv,float x,float y,float w,float h,unsigned col){
    if(w<=0 || h<=0 || x>=480 || y>=272 || x+w<0 || y+h<0)return;
    if(active!=page){
        if(page<0)sceGuDisable(GU_TEXTURE_2D);
        else{
            if(active<0)sceGuEnable(GU_TEXTURE_2D);
            sceGuTexImage(0,512,512,512,pages[page]);
        }
        active=page;
    }
    if(last_color!=col){sceGuColor(col);last_color=col;}
    Vertex *a=sceGuGetMemory(2*sizeof(Vertex));
    a[0]=(Vertex){u,v,x,y,0};
    a[1]=(Vertex){u+du,v+dv,x+w,y+h,0};
    sceGuDrawArray(GU_SPRITES,GU_TEXTURE_32BITF|GU_VERTEX_32BITF|GU_TRANSFORM_2D,2,0,a);
}
static void image(Frame r,float cx,float cy,float scale,int dir,unsigned color){
    float w=r.w*scale,h=r.h*scale;
    quad(r.page,dir>0?r.x:r.x+r.w,r.y,dir*r.w,r.h,cx-w*.5f,cy-h*.5f,w,h,color);
}
static float lerp(float from,float to,float f){return from+(to-from)*f;}
#include "transitions.h"
static const signed char *prey_order(const Game *g){
    return g->expanded?stage_meta(g->stage)->prey:ART_PREY[g->stage-1];
}
#include "dc_art.h"
#include "ocean.h"

#include "classic.h"
#include "aquarium.h"
#include "effects.h"
#include "screens.h"

void render_frame(const Game *g,float fraction,const unsigned best[2],int save_error,int silent){
    if(g->expanded && (g->scene==INTRO||g->scene==PLAY||g->scene==CLEARED||
       g->scene==PAUSE||g->scene==FLEE||g->scene==MERMAID||g->scene==CLEARING))
        dc_prepare(g);
    if(!g->expanded)dc_art_stage=0;
    /* Apply saved and newly selected languages even when Start or Done was
       processed in the same display frame as a language change. */
    if(copy.languages&&g->language!=language)load_language("type.bin",g->language);
    begin();
    sceGuClear(GU_COLOR_BUFFER_BIT);
    if(g->scene!=MAP&&g->scene!=SELECT_STAGE)map_camera=(MapCamera){0};
    fraction=display_phase(g,fraction);
    int notice=award_notice(g);
    if(notice>=0 || g->scene==ACHIEVEMENTS)achievements_screen(g,best,notice);
    else switch(g->scene){
    case SPLASH:opening_screen(g);break;
    case AQUARIUM:aquarium_screen(g,fraction);aquarium_caption(g);break;
    case CONTROLS:controller_screen(g,fraction);break;
    case TITLE:case OPTIONS:
        title(g,best[g->timed],silent);
        if(g->scene==OPTIONS)options_screen(g);
        break;
    case MAP:case SELECT_STAGE:
        map_screen(g,fraction);
        if(g->scene==MAP)stage_backdrop(HZ-g->menuTicks-fraction);
        break;
    case INTRO:stage_intro(g,fraction);break;
    case CLEARED:results_screen(g);break;
    case SAVER:saver_screen(g);break;
    case LOST:game_over(g);break;
    case DONE:game_won(g);break;
    case ENTRY:name_entry(g);break;
    case SCORES:scores_screen(g);break;
    case CREDITS:credits_screen(g);break;
    default:
        water_screen(g,fraction);
        if(water_scene(g)==CLEARING)stage_backdrop(g->clearTimer-fraction);
        if(g->scene==PAUSE)pause_screen(g);
        break;
    }
    if(save_error)classic_info14(240,255,1,CLASSIC_SCALE,WHITE,"Save failed");
    end();
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
}
