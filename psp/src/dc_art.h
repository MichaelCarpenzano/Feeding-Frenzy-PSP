#pragma once

/* Sheet coordinates are in PSP texels. Keep each sprite's original canvas
   size for gameplay so animation and collision boxes share the same scale. */
enum { DC_BACKGROUND=ART_PAGES+1, DC_SWIMMERS=ART_PAGES+2 };
typedef struct {uint16_t w,h,turns,actions;} DcCanvas;
static DcCanvas dc_canvas[17];
static unsigned char dc_slot[GROUPS];
static int dc_art_stage;
#include "dc_legacy_chart.h"
static void dc_prepare(const Game *g){
    int stage=g->stage;
    const DlcStage *m=stage_meta(stage);
    if(m->panel && g->scene==INTRO){
        if(dc_art_stage==-stage)return;
        uint16_t *left=pages[DC_BACKGROUND],*right=pages[DC_SWIMMERS];
        int version=dlc_chart_read(m->panel,left,right);
        if(version==1)dc_legacy_chart(m->panel,left,right);
        dc_art_stage=version?-stage:0;
        if(!version)return;
        /* Replicate the bottom row for subpixel sampling at the coast. */
        memcpy(left+480*512,left+479*512,386*2);
        memcpy(right+480*512,right+479*512,258*2);
#ifdef __mips__
        sceKernelDcacheWritebackRange(pages[DC_BACKGROUND],2*sizeof pages[0]);
#endif
        return;
    }
    if(stage==dc_art_stage)return;
    dc_art_stage=0;
    if(!dlc_art_read(0,m->backdrop,pages[DC_BACKGROUND]))return;
    /* The unused bottom 160 rows of the background hold the player. */
    static struct {DcCanvas header;uint16_t pixels[512*144];} scratchArt;
    if(!dlc_art_read(2,m->player,&scratchArt))return;
    dc_canvas[0]=scratchArt.header;
    memcpy(&pages[DC_BACKGROUND][352*512],scratchArt.pixels,sizeof scratchArt.pixels);
    unsigned char seen[256]={0};
    int n=0;
    for(int i=0;i<GROUPS;i++){
        unsigned id=m->skins[i];
        if(id && !seen[id] && n<16){
            if(!dlc_art_read(1,id,&scratchArt))return;
            int x=n%4*128,y=n/4*128;
            for(int j=0;j<128;j++)
                memcpy(&pages[DC_SWIMMERS][(y+j)*512+x],scratchArt.pixels+j*128,256);
            seen[id]=++n;
            dc_canvas[n]=scratchArt.header;
        }
        dc_slot[i]=seen[id];
    }
#ifdef __mips__
    sceKernelDcacheWritebackRange(pages[DC_BACKGROUND],2*sizeof pages[0]);
#endif
    dc_art_stage=stage;
}
/* The two map tiles share a one-texel border at source x=384.
   The card and Back control remain in screen space during the pan. */
static inline int dc_challenge_image(const Game *g,float fraction){
    if(!g->expanded||g->stage<=0||dc_art_stage!=-g->stage)return 0;
    ChallengeView v=challenge_view(g,fraction);
    for(int x=0;x<640;x+=32){
        int second=x>=384;
        quad(second?DC_SWIMMERS:DC_BACKGROUND,1+x-second*384,0,32,480,
             x*v.zoom-v.left,-v.top,32*v.zoom,480*v.zoom,WHITE);
    }
    quad(DC_SWIMMERS,260,1,242,138,v.right?232:6,v.cardY,242,138,WHITE);
    return 1;
}
static void dc_draw(int slot,int cell,float x,float y,float scale,int dir,unsigned color){
    int size=slot?32:48,cols=slot?4:10;
    int u=(slot?(slot-1)%4*128:0)+cell%cols*size+1;
    int v=(slot?(slot-1)/4*128:352)+cell/cols*size+1;
    float w=dc_canvas[slot].w*scale,h=dc_canvas[slot].h*scale;
    int du=size-2;
    quad(slot?DC_SWIMMERS:DC_BACKGROUND,dir<0?u+du:u,v,dir<0?-du:du,du,x-w/2,y-h/2,w,h,color);
}
static inline int dc_portrait(const Game *g,int i,float x,float y,float scale,unsigned alpha){
    if(!g->expanded||dc_art_stage!=g->stage||(unsigned)i>=GROUPS)return 0;
    int slot=dc_slot[i];
    if(!slot)return 0;
    DcCanvas r=dc_canvas[slot];
    dc_draw(slot,0,x,y,scale*fminf(30.f/r.w,20.f/r.h),1,RGBA(255,255,255,alpha));
    return 1;
}
static int dc_swim(const Game *g,int group,int tick,int turn,int idle,int bite,
                   float x,float y,float scale,int dir,unsigned color){
    if(!g->expanded||dc_art_stage!=g->stage)return 0;
    int slot=group<0?0:dc_slot[group];
    if(group>=0 && !slot)return 0;
    DcCanvas r=dc_canvas[slot];
    int cell=slot?(tick/2%15)*8/15:tick/2%15;
    if(!slot && g->special && (r.actions&4)){
        cell=26+(g->special<4?g->special-1:3);
        scale*=1.35f;
    }else if(bite && !slot && (r.actions&2))cell=20+(12-bite)/2;
    else if(turn && (turn-1)/3<r.turns)cell=(slot?8:15)+(turn-1)/3;
    else if(idle && (r.actions&1))cell=slot?15:26+tick/5%4;
    dc_draw(slot,cell,x,y,.6f*scale,dir,color);
    return 1;
}
static void dc_scenery(const Game *g,float left,float top,float t){
    float w=.6f*g->level->width,h=.6f*g->level->height;
    if(w<480){left=0;w=480;}
    for(int u=0;u<512;u+=32)
        quad(DC_BACKGROUND,u,.5f,32,351,left+w*u/512,top,w/16,h,WHITE);
    for(int i=0;i<21;i++){
        float py=290-fmodf(i*53+t*(.42f+(i%4)*.13f)-top*.35f+128,310.f);
        float px=fmodf(i*83+left*.35f+550,510.f)-15+5*sinf(t*.034f+i);
        image(ART_BUBBLE,px,py,.18f+.11f*(i%4),1,RGBA(240,255,255,140));
    }
}
