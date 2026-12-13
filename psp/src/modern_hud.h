#pragma once

/* gameHud_hdtv.xml splits the display between two independent panels.
   The PSP packer fits the panels and original fonts below the current
   language's text in type.bin (tools/localize.py, hud_graphics). */
static const Frame modern_growth={ART_PAGES,2,360,194,47};
static const Frame modern_score={ART_PAGES,200,360,152,47};
static const Frame modern_life={ART_PAGES,356,360,54,20};
static const Frame modern_marker={ART_PAGES,416,360,9,7};

/* digiFont_figs.xml, Segoe TV. Preserve the original variable bearings,
   but scale the longest scores down to the width of the black well. */
static void modern_digits(float anchor,float cy,int align,float limit,const char *text){
    static const ClassicGlyph digits[128]={
        [',']={101,0,5,20,-1,4}, [':']={225,0,4,20,0,4}, ['X']={43,20,13,20,-1,11},
        ['0']={126,0,10,20,0,9}, ['1']={136,0,10,20,0,9}, ['2']={146,0,10,20,0,9},
        ['3']={156,0,9,20,0,9}, ['4']={165,0,11,20,-1,9}, ['5']={176,0,9,20,0,9},
        ['6']={185,0,10,20,0,9}, ['7']={195,0,10,20,0,9}, ['8']={205,0,10,20,0,9},
        ['9']={215,0,10,20,0,9}
    };
    float width=classic_width(digits,text);
    if(!width)return;
    float scale=fminf(.86f,limit/width);
    float pen=anchor-width*scale*(align==2?1.f:.5f);
    for(;*text;text++){
        const ClassicGlyph *c=&digits[(unsigned char)*text];
        quad(ART_PAGES,c->u,410+c->v,c->w,c->h,pen+c->bearing*scale,
             cy-10*scale,c->w*scale,c->h*scale,WHITE);
        pen+=c->advance*scale;
    }
}

static void modern_meter(float x,float y,float width,float fill,unsigned color){
    if(fill<=0)return;
    fill=fminf(1,fill);
    Frame f=ART_METER;
    quad(f.page,f.x,f.y,fill*f.w,f.h,x,y,fill*width,4,color);
}

static void modern_panels(const Game *g,int progress){
    const Stage *s=g->level;
    image(modern_growth,101,23.5f,1,1,WHITE);
    image(modern_score,401,25.5f,1,1,WHITE);
    if(!g->timed)image(modern_life,452,36,1,1,WHITE);
    modern_meter(48,33,133,(float)progress/s->goal,WHITE);
    if(!s->bonus&&stage_mode(g)!=DC_SURVIVAL)for(int i=0;i<2;i++){
        if(s->threshold[i]<=0||s->threshold[i]>=s->goal)continue;
        float x=48+133.f*s->threshold[i]/s->goal;
        image(modern_marker,x,29,1,1,WHITE);
        image(ART_MARKER,x,41,.56f,1,WHITE);
    }
    if(ability_kind(g)!=DC_NONE){
        float ratio=(float)g->charge/MAX_CHARGE;
        modern_meter(362,36,56,ratio,ratio<.5f?RGBA(255,28,28,255):WHITE);
    }
}

/* Seven letters from the Xbox SF Fedora sheet. Both HUDs follow the
   same combo state, including the final six-tick fade. */
static void modern_chain(const Game *g){
    static const int widths[]={31,32,31,33,34,28,16};
    static const int steps[]={20,24,21,24,22,18,8};
    static const int offsets[]={1,0,1,0,-1,3,2};
    float x=205.75f;
    for(int i=0,u=1;i<7;i++){
        quad(ART_PAGES,u,455,widths[i],50,x+.5f*offsets[i],37,.5f*widths[i],25,chain_color(g,i));
        u+=widths[i]+2;
        x+=steps[i]*.5f;
    }
}
