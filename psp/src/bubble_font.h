#pragma once

/* The original English labels are paintings, not the menu text font.
   Redrawn at display size from Exit (E,x), Options (p,n) and Game (a,e).
   The d uses the bowl of the p with the stem on the opposite side.
   Four coverage nibbles per row, from the cap line to the descender.
   Leave one pixel between stems for the dark outline. */
static const uint16_t bubble_letters[][14]={
    /* E */ {0x017b,0x9ffd,0x9f2b,0xae01,0xbd00,0xddb0,0xfdc0,0xfc20,0xfb00,0xfa00,0xfa08,0xfb1b,0xfeef,0},
    /* x */ {0,0,0xec1f,0xae0d,0x8e0e,0x4f5b,0x0fe5,0x0df0,0x0bf6,0x0bfc,0x485f,0xb33f,0xec6f,0},
    /* p */ {0,0,0xfcb9,0xad6f,0xad2f,0xad1f,0xad1f,0xad1f,0xad1f,0xbd5f,0xcdd9,0xbe00,0xad00,0xdd00},
    /* a */ {0,0,0x6dd8,0xf64f,0xa12f,0x036f,0x6d9f,0xe53f,0xf22f,0xf22f,0xf22f,0xc55f,0x8ddf,0},
    /* n */ {0,0,0xfba9,0xbc7f,0xbb2f,0xcb2f,0xcb2f,0xcb2f,0xcb2f,0xcb2f,0xbb2f,0xbb2f,0xec6f,0},
    /* d */ {0x00ce,0x005f,0x5daf,0xc75f,0xe34f,0xf23f,0xf23f,0xf23f,0xf23f,0xf23f,0xe33f,0xc65f,0x6dce,0},
    /* e */ {0,0,0x6dc5,0xe55e,0xf22f,0xf32f,0xf46e,0xfec9,0xf500,0xf400,0xe401,0xb81b,0x5db4,0},
};

/* Custom condensed alphabet for the two short lines below Expanded.
   Each row encodes the illuminated columns of one letter, left to right.
   Position each letter separately so the counters stay open at 10px. */
static int small_letter(int x,int y,int lower){
    static const unsigned char strokes[][10]={
        {31,21,4,4,4,4,4,4,4,14},          /* T */
        {4,0,12,4,4,4,4,4,4,14},           /* i */
        {0,0,119,73,73,73,73,73,73,73},    /* m */
        {0,0,6,9,9,15,8,8,9,6},            /* e */
        {4,4,10,10,10,10,14,17,17,17},     /* A */
        {4,4,14,4,4,4,4,4,5,2},            /* t */
        {0,0,6,9,1,7,9,9,9,7},             /* a */
        {0,0,6,9,8,8,8,8,9,6},             /* c */
        {8,8,9,9,10,12,12,10,9,9},         /* k */
        {4,4,4,4,4,4,4,0,4,4}              /* ! */
    };
    static const unsigned char time_line[][2]={{8,0},{13,1},{20,2},{25,3}};
    static const unsigned char attack_line[][2]={{4,4},{9,5},{13,5},{17,6},{22,7},{27,8},{32,9}};
    const unsigned char (*line)[2]=lower?attack_line:time_line;
    if((unsigned)y>=10)return 0;
    for(int i=0;i<(lower?7:4);i++){
        int bit=4+line[i][0]-x;
        if((unsigned)bit<7 && (strokes[line[i][1]][y]&(1<<bit)))return 15;
    }
    return 0;
}
static int bubble_coverage(int x,int y,int timed){
    if(timed && y>=13)return small_letter(x,y>=24?y-24:y-13,y>=24);
    /* Follow the dome of the lens so the E and final d clear the rim. */
    if(x<5 || x>=35)y-=timed?2:1;
    else if(timed && (x<10 || x>=30))y--;
    /* Shorter stems make room for the third line. */
    if(timed && y>=6)y+=2;
    static const unsigned char expanded[]={0,1,2,3,4,5,6,5};
    if((unsigned)x>=40 || (unsigned)y>=14 || x%5==4)return 0;
    return (bubble_letters[expanded[x/5]][y]>>(12-4*(x%5)))&15;
}

/* Interpolate two GU_PSM_4444 texels without mixing neighbouring channels. */
static uint16_t bubble_mix(uint16_t a,uint16_t b,int weight){
    unsigned out=0;
    for(int i=0;i<16;i+=4)
        out|=((((a>>i)&15)*(15-weight)+((b>>i)&15)*weight+7)/15)<<i;
    return out;
}

static uint16_t bubble_type(uint16_t glass,int x,int y,int focus,int timed){
    int c=bubble_coverage(x,y,timed),rim=c,soft=0;
    for(int j=-2;j<=2;j++)for(int i=-2;i<=2;i++){
        int value=bubble_coverage(x+i,y+j,timed);
        int d=i*i+j*j;
        if(d==1)soft+=value;
        int strength=value-(d==1?1:d==2?5:d<=5?9:13);
        if(strength>rim)rim=strength;
    }
    c=(c*12+soft+8)/16;
    /* The gold and sea-green strokes darken towards the baseline. */
    int gradient=y<0?0:y<13?y+1:(y-13)%11+2;
    uint16_t face=focus?bubble_mix(0xfcff,0xfade,gradient):bubble_mix(0xfeeb,0xfcc9,gradient);
    return bubble_mix(bubble_mix(glass,0xf433,rim),face,c);
}

static uint16_t bubble_sample(Frame r,float x,float y){
    int u=(int)x,v=(int)y,fx=(int)((x-u)*15+.5f),fy=(int)((y-v)*15+.5f);
    const uint16_t *p=pages[r.page]+(r.y+v)*512+r.x+u;
    return bubble_mix(bubble_mix(p[0],p[1],fx),bubble_mix(p[512],p[513],fx),fy);
}

/* Match the two source buttons in the row above, including the slightly
   shorter Time Attack lens. Keep the original rim and focus halo intact. */
static void prepare_bubbles(void){
    for(int k=0;k<4;k++){
        int focus=k&1,timed=k/2;
        Frame dst=ART_EXPANDED[k],src=ART_MAIN_BUTTON[k];
        float scale=(float)dst.w/src.w;
        int top=(int)roundf((dst.h-src.h*scale)*.5f);
        for(int y=0;y<62;y++)for(int x=0;x<62;x++){
            if(y<top||y+.5f>=top+src.h*scale)continue;
            uint16_t pixel=bubble_sample(src,(x+.5f)/scale-.5f,(y+.5f-top)/scale-.5f);
            /* Restore the sampled glass colour only under the replaced ink. */
            int dx=2*x-61,dy=2*y-61;
            if(dx*dx+dy*dy<47*47 && (y<30 || timed)){
                pixel=focus?0x5998:0x3998;
                if(x>=9&&x<=52&&y>=13&&y<=(timed?50:30))
                    pixel=bubble_type(pixel,x-11,y-(timed?15:16),focus,timed);
            }
            pages[dst.page][(dst.y+y)*512+dst.x+x]=pixel;
        }
    }
}
