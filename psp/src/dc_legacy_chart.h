/* Old packs carry only a 364x272 snapshot. Unpack it once on entry,
   retaining the same zoom, controls and fixed caption as native charts. */
static uint16_t dc_blend4444(unsigned a,unsigned b,int amount){
    /* Blend red/blue and green/alpha simultaneously in separate lanes. */
    unsigned rb=((a&0x0f0f)*(16-amount)+(b&0x0f0f)*amount+0x0808)>>4;
    unsigned ga=(((a>>4)&0x0f0f)*(16-amount)+((b>>4)&0x0f0f)*amount+0x0808)>>4;
    return (rb&0x0f0f)|((ga&0x0f0f)<<4);
}
static uint16_t dc_legacy_texel(const uint16_t *src,int x,int y){
    /* Sample the corresponding center in 1/16 texels. */
    int u=((2*x+1)*364*8)/640-8,v=((2*y+1)*272*8)/480-8;
    if(u<0)u=0;
    if(v<0)v=0;
    if(u>363*16)u=363*16;
    if(v>271*16)v=271*16;
    const uint16_t *a=src+512*(v>>4)+(u>>4);
    uint16_t top=dc_blend4444(a[0],a[1],u&15);
    if(!(v&15))return top;
    return dc_blend4444(top,dc_blend4444(a[512],a[513],u&15),v&15);
}
static void dc_legacy_fish(uint16_t *src,int panel){
    /* FFM1 contains a separate highlighted fish. Earlier packs use the
       original map portraits or the selected pin for DLC-only species. */
    const uint16_t *m=src+364;
    int x=m[2],y=m[3],w=m[4],h=m[5];
    const uint16_t *fish=src+512+364;
    int fw=w,fh=h;
    if(m[0]!=0x4646 || m[1]!=0x314d || !w || !h || w>148 || h>271 ||
       x+w>364 || y+h>272){
        static const short fallback[][3]={
            {136,169,1},{279,230,2},{310,161,3},{324,95,4},{239,57,0},
            {89,141,-1},{219,186,-1},{279,232,-1},{154,99,-1}
        };
        const short *p=fallback[panel-1];
        Frame r=p[2]<0?ART_MAP_PIN[3]:ART_MAP_FISH[p[2]*3+2];
        fish=pages[r.page]+r.y*512+r.x;
        fw=r.w;fh=r.h;
        w=p[2]<0?fw:(fw*364+320)/640;
        h=p[2]<0?fh:(fh*272+240)/480;
        x=p[0]-w/2;y=p[1]-h/2;
    }
    for(int j=0;j<h;j++)for(int i=0;i<w;i++){
        uint16_t c=fish[j*fh/h*512+i*fw/w];
        uint16_t *d=src+(y+j)*512+x+i;
        *d=dc_blend4444(*d,c,((c>>12)*16+7)/15)|0xf000;
    }
}
static void dc_legacy_chart(int panel,uint16_t *left,uint16_t *right){
    uint16_t *src=left+240*512;
    dc_legacy_fish(src,panel);
    int frame=panel+1; /* Texture IDs start at infoFrame2. */
    /* Keep the frame, the overhanging title and Andy's four decorations. */
    for(int y=105;y<243;y++)for(int x=0;x<242;x++){
        uint16_t c=dc_legacy_texel(src,x,y);
        int inside=x>=17 && x<217 && y>=139 && y<223;
        if(y>=123 && y<144 && (frame==6||(x>=32&&x<204))){
            int r=c&15,g=(c>>4)&15,b=(c>>8)&15;
            if(r+g+b<16 || (r>b+3 && (g>b+2 || r>g+2)))inside=1;
        }
        if(frame==6 && y>=141 && y<149 && x>215 && x<234)inside=1;
        if(frame==7){
            int dx=x<120?x-19:x-220,dy=y-126;
            if(dx*dx+dy*dy<=19*19)inside=1;
            dx=x<120?x-19:x-216;dy=y-225;
            if(dx*dx+dy*dy<=14*14)inside=1;
        }
        right[512*(1+y-105)+260+x]=inside?c:0;
    }
    /* Restore land behind the detached card using the Deluxe chart.
       Work downward: the 272-row source stays ahead of both writers. */
    Frame land=ART_MAP[0];
    for(int y=0;y<480;y++){
        for(int x=0;x<640;x++){
            int clear=(x>=14&&x<221&&y>=119&&y<230) ||
                (frame==6&&x<237&&y>=118&&y<155) ||
                (frame==7&&((x<242&&y>=104&&y<154)||
                 ((x<37||(x>=194&&x<236))&&y>=206&&y<246)));
            uint16_t c=clear?pages[land.page][(land.y+y)*512+land.x+1+x*117/100]:
                dc_legacy_texel(src,x,y);
            if(x>=230&&x<=411&&y>=436&&y<=460)
                c=dc_legacy_texel(src,232+(x-230)%30,y-27);
            if(x<=384)left[y*512+1+x]=c;
            if(x>=383)right[y*512+1+x-384]=c;
        }
        left[y*512]=left[y*512+1];
        right[y*512+257]=right[y*512+256];
    }
}
