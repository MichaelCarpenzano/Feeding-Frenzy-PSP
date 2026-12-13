#pragma once

/* The original menus use a centered 640 x 480 canvas. The HUD artwork has
   two wider meter wells and fills the entire 480 x 48 display strip. */
#define CLASSIC_SCALE (272.f/480.f)
static inline float classic_x(float x){return 240+(x-320)*CLASSIC_SCALE;}
static inline float classic_y(float y){return y*CLASSIC_SCALE;}
enum { HUD_EXTRA=HUD_GROWTH_EXTRA+HUD_SCORE_EXTRA, GROWTH_X=79, GROWTH_W=239+HUD_GROWTH_EXTRA };
static inline float hud_x(float x){return x*480.f/(640+HUD_EXTRA);}
static inline float hud_y(float y){return y*HUD_H/84.f;}
static inline float hud_right(float x){return hud_x(x+HUD_EXTRA);}

static int classic_char(const ClassicGlyph *glyphs,unsigned char c){
    if(c>126||c<32||(!glyphs[c].w&&c!=' '))return glyphs['?'].w?'?':' ';
    return c;
}
static int classic_width(const ClassicGlyph *glyphs,const char *text){
    int width=0;
    while(*text && *text!='\n'){
        const ClassicGlyph *ch=&glyphs[classic_char(glyphs,(unsigned char)*text++)];
        width+=ch->w?ch->advance:5;
    }
    return width;
}
static void classic_print(Frame sheet,const ClassicGlyph *glyphs,float x,float y,int align,
                          float scale,unsigned color,const char *text){
    if(language>0){
        const char *s=lookup(text);
        if(s){
            int header=glyphs==ART_MENU_GLYPHS;
            float width=header?(align==2?117:220):(align==1?216:116);
            float size=header?15:11;
            localized(x,y+1,align,width,size+2,size,color,s);
            return;
        }
    }
    while(*text){
        const char *end=text;
        int width=0,height=0;
        while(*end&&*end!='\n'){
            const ClassicGlyph *g=&glyphs[classic_char(glyphs,(unsigned char)*end++)];
            width+=g->w?g->advance:5;
            if(g->h)height=g->h-2;
        }
        float cursor=x-(align==1?.5f:align==2?1.f:0.f)*width*scale;
        while(text<end){
            int c=classic_char(glyphs,(unsigned char)*text++);
            const ClassicGlyph *g=&glyphs[c];
            if(c!=' ')quad(sheet.page,sheet.x+g->u,sheet.y+g->v,g->w,g->h,
                           cursor+g->bearing*scale,y-scale,g->w*scale,g->h*scale,color);
            cursor+=(g->w?g->advance:5)*scale;
        }
        if(!*text)break;
        text++;
        y+=(height?height:20)*scale;
    }
}

/* x,y are PSP pixels, measured at the top of the line. Align 0/1/2 is
   left/center/right. The stored glyph metrics include each font's side bearings. */
#define CLASSIC_FONT(name,id) \
    static inline void name(float x,float y,int align,float scale,unsigned color,const char *text){ \
        classic_print(ART_##id##_FONT,ART_##id##_GLYPHS,x,y,align,scale,color,text); \
    }
CLASSIC_FONT(classic_text,MENU)
CLASSIC_FONT(classic_info,INFO)
CLASSIC_FONT(classic_info14,PARA)
CLASSIC_FONT(classic_score,SCORE)
CLASSIC_FONT(classic_frenzy,FRENZY)
CLASSIC_FONT(classic_button_text,BUTTON)
CLASSIC_FONT(classic_small,SMALL)
#undef CLASSIC_FONT
static inline void classic_info12(float x,float y,int align,float scale,unsigned color,const char *text){
    classic_info14(x,y,align,scale*(12.f/14.f),color,text);
}

/* playerEat and playerEatNegative in splats.xml both fly for one second. */
static void classic_points(int x,int y,int points,int ticks){
    if(ticks<=0)return;
    char buf[16];
    snprintf(buf,sizeof buf,"%+d",points);
    float t=ticks>=HZ?0.f:(HZ-ticks)/(HZ-1.f);
    classic_frenzy(lerp(x,hud_right(points<0?570:545),t),
                   lerp(y,hud_y(points<0?6:10),t),1,CLASSIC_SCALE*lerp(.9f,.5f,t),
                   points<0?RGBA(255,26,9,255):WHITE,buf);
}

static void classic_strip(Frame r,float x,float y){
    for(int i=0;i<r.w;i+=32){
        int span=r.w-i<32?r.w-i:32;
        quad(r.page,r.x+i,r.y,span,r.h,x+i,y,span,r.h,WHITE);
    }
}
static inline void classic_background(void){classic_strip(ART_PLAIN_BG,0,0);}
static inline void classic_info_frame(void){
    classic_background();
    image(ART_INFOFRAME,240,136,CLASSIC_SCALE/.75f,1,RGBA(255,255,255,230));
}
static inline void classic_popup(void){
    image(ART_POPUP,classic_x(92+457*.5f),classic_y(50+394*.5f),CLASSIC_SCALE,1,WHITE);
}
static inline void classic_extras(int stage){
    for(unsigned i=0;i<sizeof ART_EXTRAS/sizeof ART_EXTRAS[0];i++){
        if(ART_EXTRAS[i].stage!=stage)continue;
        Frame r=ART_EXTRAS[i].art;
        quad(r.page,r.x,r.y,r.w,r.h,ART_EXTRAS[i].x,ART_EXTRAS[i].y,r.w,r.h,
             RGBA(255,255,255,ART_EXTRAS[i].alpha));
    }
}
static void shell_label(float x,float y,float width,const char *text){
    /* The original button font is dark on a pale shell. Translated glyphs
       have a white mask, so tint them to match and keep clear of the rim. */
    if(language>0 && lookup(text)){
        localized(roundf(x),roundf(y)-7,1,width-12,14,12,RGBA(22,57,54,255),lookup(text));
    }else classic_button_text(x-CLASSIC_SCALE,y-14.5f*CLASSIC_SCALE,1,CLASSIC_SCALE,WHITE,text);
}
static inline void classic_button(float x,float y,int selected,const char *text){
    Frame r=ART_BUTTON[!!selected];
    image(r,x,y,CLASSIC_SCALE,1,WHITE);
    shell_label(x,y,r.w*CLASSIC_SCALE,text);
}
static inline void classic_small_button(float x,float y,int selected,const char *text){
    Frame r=ART_SMALL_BUTTON[!!selected];
    image(r,x,y,CLASSIC_SCALE,1,WHITE);
    shell_label(x,y,r.w*CLASSIC_SCALE,text);
}
static inline void classic_counter(float x,float y,int selected,const char *text){
    unsigned color=selected?RGBA(0,255,255,255):WHITE;
    if(language>0){
        quad(ART_COUNTER.page,ART_COUNTER.x,ART_COUNTER.y,ART_COUNTER.w,ART_COUNTER.h,
             x-40,y-13,80,26,RGBA(255,255,255,230));
        localized(x,y-7,1,68,14,11,color,translation(text,text));
    }else{
        image(ART_COUNTER,x,y,CLASSIC_SCALE,1,RGBA(255,255,255,230));
        classic_info(x,y-13*CLASSIC_SCALE,1,CLASSIC_SCALE,color,text);
    }
}

/* Pin positions are in the original 640 x 480 map. Track the visible focus
   in that space so a second press can redirect a pan without a jump. */
typedef struct {
    int target,source,choosing;
    float start,duration,last,fromX,fromY,slopeX,slopeY;
} MapCamera;
typedef struct {float x,y,left,top;} MapView;
static MapCamera map_camera;

/* Hermite tangents are velocities scaled by pan duration. Keep motion
   toward the new pin and bound it so a reversal cannot overshoot. */
static float map_slope(float delta,float tangent){
    return delta>0?fminf(3*delta,fmaxf(0,tangent)):fmaxf(3*delta,fminf(0,tangent));
}
static MapView map_view(MapCamera *cam,int selected,int from,float now,int choose){
    int source=choose?0:from;
    if(!cam->target || now<cam->last || source!=cam->source || (choose&&!cam->choosing)){
        /* Automatic travel starts at map tick zero even when a display
           frame was skipped. Confirming a choice keeps its running pan. */
        int pin=(source?source:selected)-1;
        *cam=(MapCamera){.target=selected,.source=source,.duration=source?22:0,
                         .fromX=ART_MAP_POS[pin][0],.fromY=ART_MAP_POS[pin][1]};
    }
    cam->last=now;cam->choosing=choose;
    float t=cam->duration?fmaxf(0,fminf(1,(now-cam->start)/cam->duration)):1;
    float tx=ART_MAP_POS[cam->target-1][0],ty=ART_MAP_POS[cam->target-1][1];
    float blend=t*t*(3-2*t),carry=t*(1-t)*(1-t);
    float x=lerp(cam->fromX,tx,blend)+cam->slopeX*carry;
    float y=lerp(cam->fromY,ty,blend)+cam->slopeY*carry;
    if(cam->target!=selected){
        float dx=ART_MAP_POS[selected-1][0]-x,dy=ART_MAP_POS[selected-1][1]-y;
        /* Ordinary adjacent pins still take nine ticks. Ease the much
           longer wrap around the chart over up to eighteen ticks. */
        float span=fmaxf(fabsf(dx),fabsf(dy));
        float duration=choose?fminf(18,9+fmaxf(0,span-80)/40):22;
        float ratio=cam->duration?duration/cam->duration:0;
        float speed=6*t*(1-t)*ratio,slope=(1-t)*(1-3*t)*ratio;
        cam->slopeX=map_slope(dx,(tx-cam->fromX)*speed+cam->slopeX*slope);
        cam->slopeY=map_slope(dy,(ty-cam->fromY)*speed+cam->slopeY*slope);
        cam->fromX=x;cam->fromY=y;
        cam->target=selected;
        cam->start=now;cam->duration=duration;
    }
    /* Ease into the horizontal travel so the active Angel Reef portrait
       clears the heading. Crop the unused top margin at Shark Reef while
       leaving the full halo and the bottom title bar inside the viewport. */
    float u=(x-115)/(592-115);
    return (MapView){x,y,u*u*(640*MAP_ZOOM-480),
                          19+(y-35)*(480*MAP_ZOOM-272-19)/(418-35)};
}

#define MAP_HEADING_X 70
#define MAP_HEADING_SCALE .42f
static void classic_map(int selected,int unlocked,MapView v,int choose){
    static const int fish[5][2]={{136,218},{248,260},{396,337},{511,225},{457,132}};
    for(int half=0;half<2;half++){
        Frame r=ART_MAP[half];
        for(int u=0;u<320;u+=32)
            quad(r.page,r.x+1+u,r.y,32,r.h,(320*half+u)*MAP_ZOOM-v.left,-v.top,
                 32*MAP_ZOOM,r.h*MAP_ZOOM,WHITE);
    }
    for(int i=0;i<5;i++){
        int state=(selected-1)/8==i?2:(unlocked>i*8?1:0);
        Frame r=ART_MAP_FISH[3*i+state];
        image(r,(fish[i][0]+r.w*.5f)*MAP_ZOOM-v.left,
              (fish[i][1]+r.h*.5f)*MAP_ZOOM-v.top,MAP_ZOOM,1,WHITE);
    }
    for(int i=0;i<STAGES;i++){
        int state=i+1<unlocked?2:i+1==unlocked?1:0;
        image(ART_MAP_PIN[state],ART_MAP_POS[i][0]*MAP_ZOOM-v.left,
              ART_MAP_POS[i][1]*MAP_ZOOM-v.top,MAP_ZOOM,1,WHITE);
    }
    image(ART_MAP_PIN[3],v.x*MAP_ZOOM-v.left,v.y*MAP_ZOOM-v.top,MAP_ZOOM,1,WHITE);
    image(ART_LOGO,MAP_HEADING_X,22,MAP_HEADING_SCALE,1,WHITE);
    if(choose && language>0){
        const char *label=translation("Choose a stage","Choose a stage");
        localized(MAP_HEADING_X+1,45,1,130,46,15,INK,label);
        localized(MAP_HEADING_X,44,1,130,46,15,GOLD,label);
    }else if(choose){
        /* The lower lines of the Windows graphic are mouse instructions. */
        Frame r=ART_MAP_CHOOSE;
        quad(r.page,r.x,r.y,r.w,83,MAP_HEADING_X-r.w*MAP_HEADING_SCALE*.5f,42,
             r.w*MAP_HEADING_SCALE,83*MAP_HEADING_SCALE,WHITE);
    }
}

/* The optional XBLA artwork occupies transparent slots in Windows-only
   packages. Check the center of the clock icon, inside the opaque dial. */
static int has_award_art(void){
    Frame r=ART_AWARD_ICON[0];
    return pages[r.page][(r.y+r.h/2)*512+r.x+r.w/2]>>12;
}
/* Center one Credits plate in each third of the 480-pixel display. */
static void title_link(int column,int selected,const char *text){
    const float center=(column+.5f)*(480.f/3),width=80;
    quad(ART_COUNTER.page,ART_COUNTER.x,ART_COUNTER.y,ART_COUNTER.w,ART_COUNTER.h,
         center-width*.5f,classic_y(430),width,classic_y(45),RGBA(255,255,255,230));
    unsigned shade=selected?RGBA(0,255,255,255):WHITE;
    if(language>0) localized(center,classic_y(441),1,width-9,14,11,shade,lookup(text));
    else classic_info(center,classic_y(440),1,CLASSIC_SCALE,shade,text);
}
static void title_line(float x,float top,float width,int focus,const char *line){
    localized(roundf(x)+1,top+1,1,width,14,14,INK,line);
    localized(roundf(x),top,1,width,14,14,focus?GOLD:WHITE,line);
}
/* Fit the title labels at the native font size. A compound such as Bestenliste
   stays on one line. Only split a longer phrase at a whole word, including
   the explicit space in the Japanese time attack label. */
static void title_label(float x,float y,float width,int focus,const char *label){
    const char *p=label,*space=strrchr(label,' ');
    int advance=0;
    while(*p){
        const Letter *l=next_letter(&p);
        advance+=l?l->advance:4;
    }
    char first[64];
    int split=advance>width && space && space>label && space[1] && space-label<(int)sizeof first;
    if(split){
        memcpy(first,label,space-label);
        first[space-label]=0;
    }
    float top=roundf(y)-(split?14:7);
    for(int i=0;i<=split;i++,top+=14){
        const char *line=i?space+1:split?first:label;
        title_line(x,top,width,focus,line);
    }
}

static void title_glass(float x,float y,float dim,int focus){
    image(ART_HUD_BUBBLE,x,y,dim/ART_HUD_BUBBLE.w,1,RGBA(25,52,105,255));
    image(ART_GLASS,x,y,dim/ART_GLASS.w,1,WHITE);
    if(focus)image(ART_GLASS,x,y,dim/ART_GLASS.w,1,WHITE);
}
static void expanded_button(int timed,int focus){
    float x=timed?279:201,y=153;
    if(language>0){
        title_glass(x,y,62,focus);
        title_line(x,y-14,56,focus,"Expanded");
        title_line(x,y,56,focus,lookup(timed?"Time Attack":"New Game"));
    }else image(ART_EXPANDED[2*timed+focus],x,y,1,1,WHITE);
}
static void title(const Game *g,unsigned best,int silent){
    (void)best;
    (void)silent;
    /* MenuStage defines three minnows, a single angel and an occasional shark. */
    classic_strip(ART_MAIN_BG,0,0);
    float t=g->ticks;
    float shark=fmodf(t*2.5f,1580.f)-240;
    draw_sprite(SPR_SHARK,g->ticks/2,shark,145+8*sinf(t*.03f),CLASSIC_SCALE/.6f,1,WHITE);
    for(int i=0;i<3;i++){
        float x=522-fmodf(t*(1.5f+.23f*i)+125*i,570.f);
        draw_sprite(SPR_MINNOW,g->ticks/2+i*4,x,70+54*i+10*sinf(t*.06f+i),.75f*CLASSIC_SCALE/.6f,-1,WHITE);
    }
    float ax=fmodf(t*1.55f+86,580.f)-50;
    draw_sprite(SPR_ANGEL,g->ticks/2,ax,169+42*sinf(t*.024f),.45f*CLASSIC_SCALE/.6f,1,WHITE);
    for(int i=0;i<18;i++){
        float x=(i*83+31)%480+4*sinf(t*.04f+i);
        float y=283-fmodf(51*i+t*(.5f+.13f*(i%4)),300.f);
        image(ART_BUBBLE,x,y,.17f+.08f*(i%4),1,RGBA(255,255,255,128));
    }
    reef_layer(BG_COUNT,0,0,t,1);
    /* Leave the animated reef visible around the options popup, without
       cut-off pieces of the title or selectable links behind the dialog. */
    if(g->scene==OPTIONS)return;
    if(g->directorsCutInstalled){
        /* Fit both lines above the first glass button. Keep the original
           logo intact on the map, splash and standard title screen. */
        const char *subtitle="Director's Cut";
        image(ART_LOGO,240,20.5f,.46f,1,WHITE);
        classic_text(241,38,1,.50f,INK,subtitle);
        classic_text(240,37,1,.50f,GOLD,subtitle);
    }else image(ART_LOGO,240,classic_y(50),CLASSIC_SCALE,1,WHITE);
    /* mainButtons has a five-unit group offset in mainmenu.xml. */
    static const int buttons[4][2]={{252,164},{392,217},{257,324},{370,358}};
    for(int i=0;i<4;i++){
        Frame r=ART_MAIN_BUTTON[i*2+(g->menu==i)];
        float x=classic_x(buttons[i][0]),y=classic_y(buttons[i][1]);
        float dim=i<2?64:56;
        if(g->directorsCutInstalled){
            x=i%2?279:201;
            y=i<2?89:214;
            dim=i<2?62:56;
        }
        if(language>0){
            static const char *labels[]={"New Game","Time Attack","Options","High Scores"};
            int focus=g->menu==i;
            title_glass(x,y,dim,focus);
            title_label(x,y,dim-6,focus,translation(labels[i],labels[i]));
            continue;
        }
        float k=g->directorsCutInstalled?dim/r.w:1.f;
        image(r,roundf(x-r.w*k*.5f)+r.w*k*.5f,roundf(y-r.h*k*.5f)+r.h*k*.5f,k,1,WHITE);
    }
    if(g->directorsCutInstalled){
        expanded_button(0,g->menu==7);
        expanded_button(1,g->menu==8);
    }
    unsigned help=RGBA(255,255,255,g->menuTicks>=HZ/2?255:510*g->menuTicks/HZ);
    /* Use the spare widescreen margins on either side of the glass buttons. */
    const float hint_scale=1.5f*CLASSIC_SCALE;
    if(!g->hideHelp&&g->directorsCutInstalled&&(g->menu==7||g->menu==8)){
        int timed=g->menu==8,x=timed?327:28;
        unsigned shadow=(help&0xff000000u)|(INK&0xffffffu);
        if(language>0){
            char buf[96];
            snprintf(buf,sizeof buf,"%s 1 - %d",translation("Stage","Stage"),DC_STAGES);
            localized(x+1,90,0,133,16,14,shadow,buf);
            localized(x,89,0,133,16,14,help,buf);
            const char *tip=lookup(timed?"tip2":"tip1");
            localized(x+1,110,0,133,112,13,shadow,tip);
            localized(x,109,0,133,112,13,help,tip);
        }else{
            const char *tip=timed?"Race the clock\nthrough all 80\nstages of\nDirector's Cut!":
                                  "Eat your way\nthrough 80 stages\nwith new fish and\nbonus challenges!";
            classic_info14(x+1,111,0,hint_scale,shadow,tip);
            classic_info14(x,110,0,hint_scale,help,tip);
        }
    }
    if(!g->hideHelp&&g->menu==3){
        if(language>0)localized(390,108,1,139,21,13,help,lookup("View"));
        else classic_info14(390,108,1,.7f,help,"Select - Aquarium");
    }
    if(!g->hideHelp&&language>0&&g->menu<2){
        const char *tip=lookup(g->menu?"tip2":"tip1");
        localized(g->menu?324:29,g->menu?82:55,0,139,108,13,(help&0xff000000u)|(INK&0xffffffu),tip);
        localized(g->menu?323:28,g->menu?81:54,0,139,108,13,help,tip);
    }
    if(!g->hideHelp&&language<=0&&g->menu<2){
        const char *tip=copy.won[g->menu].tip;
        if(!*tip)tip=g->menu?"Race the clock\nwith unlimited\nlives!":
                            "Grow your fish\nthrough all\n40 stages!";
        int x=g->menu?328:50,y=g->menu?80:50;
        classic_info14(x+1,y+1,0,hint_scale,(help&0xff000000u)|(INK&0xffffffu),tip);
        classic_info14(x,y,0,hint_scale,help,tip);
    }
    static const char *const links[]={"Controls","Achievements","Credits"};
    for(int i=0;i<3;i++) title_link(i,g->menu==4+i,links[i]);
}

static void prey_portrait(const Game *g,int i,float x,float y,float scale,unsigned alpha){
    if(g->expanded && dc_portrait(g,i,x,y,scale/CLASSIC_SCALE,alpha))return;
    const Group *a=&g->level->groups[i];
    int skin=g->expanded?0:ART_SKIN[g->stage-1][i];
    if(a->sprite<=SPR_TUNA)
        image(art_skin_hud(skin,a->sprite),x,y,scale,1,
              (fish_color(a,skin,0)&0xffffffu)|(alpha<<24));
}
static void classic_prey(const Game *g){
    const Stage *s=g->level;
    if(g->stage<1||g->stage>stage_count(g))return;
    const signed char *order=prey_order(g);
    int columns=3;
    if(g->expanded){
        columns=0;
        while(columns<4 && order[columns]>=0 && order[columns]<s->count)columns++;
        if(!columns)return;
    }
    for(int slot=0,column=0;slot<4;column++){
        int i=order[slot];
        if(i<0||i>=s->count)break;
        int tier=prey_tier(s,&s->groups[i]),end=slot+1;
        while(!g->expanded&&end<4&&order[end]>=0&&order[end]<s->count&&tier<3&&
              prey_tier(s,&s->groups[order[end]])==tier)end++;
        /* Species unlocked together share one position on the growth bar. */
        int count=end-slot;
        float scale=CLASSIC_SCALE*(count==1?1.f:1.7f/count);
        float center=modern_hud(g)?47+135.f*(column+.5f)/columns:
                          hud_x(GROWTH_X+GROWTH_W*(column+.5f)/columns);
        float x=center-30*scale*(count-1),y=modern_hud(g)?16:hud_y(28);
        for(;slot<end;slot++,x+=60*scale){
            i=order[slot];
            const Group *a=&s->groups[i];
            prey_portrait(g,i,x,y,scale,255);
            /* 432ACD toggles the dimming bubble, leaving the fish in color. */
            if(!can_eat_group(g,a))image(ART_HUD_BUBBLE,x,y,scale,1,WHITE);
        }
    }
}

/* A visible portrait can represent several spawn groups, e.g. Stage 18's
   solitary and schooling surgeonfish. Keep distinct sizes and skins apart. */
static uint64_t portrait_groups(const Game *g,int index){
    const Stage *s=g->level;
    const Group *portrait=&s->groups[index];
    const unsigned char *skins=g->expanded?stage_meta(g->stage)->skins:ART_SKIN[g->stage-1];
    uint64_t groups=0;
    for(int i=0;i<s->count;i++){
        const Group *a=&s->groups[i];
        if(a->sprite==portrait->sprite&&skins[i]==skins[index]&&a->size==portrait->size)
            groups|=UINT64_C(1)<<i;
    }
    return groups;
}
static int portrait_count(const Game *g,int index){
    uint64_t groups=portrait_groups(g,index);
    int total=0;
    for(int i=0;i<g->level->count;i++)if(groups&(UINT64_C(1)<<i))total+=g->taken[i];
    return total;
}

/* Deluxe 0x40C240 walks the menu templates in order, each time choosing
   a smaller, uneaten fish. 0x40BF00 puts its icon at (50,45) for 2.2 s. */
static void classic_tip(const Game *g){
    enum { HOLD=66, FADE=6 };
    int t=g->tipTicks;
    if(g->hideHelp||g->dying||g->stage<1||g->stage>stage_count(g)||t<0||t>=4*HOLD+FADE)return;
    const Stage *s=g->level;
    const signed char *order=prey_order(g);
    int prey[4];
    int count=0;
    for(int slot=3;slot>=0;slot--){
        int i=order[slot];
        if(i<0||i>=s->count)continue;
        const Group *a=&s->groups[i];
        if(!can_eat_group(g,a)||a->sprite>SPR_TUNA||(g->tipSeen&portrait_groups(g,i)))continue;
        prey[count++]=i;
    }
    int length=count*HOLD;
    if(!count||t>=length+FADE)return;
    int i=prey[t<length?t/HOLD:count-1];
    int alpha=t<FADE?255*t/FADE:t>length?255*(length+FADE-t)/FADE:255;
    /* Near the HUD there is no room above the player. Keep the full bubble
       outside the sprite and switch sides at the edge of the screen. */
    float px=(g->player.x-g->camX)*.6f,py=water_top(g,1)+g->player.y*.6f;
    float hw=classic_y(ART_HELP_GREEN.w*.5f),hh=classic_y(ART_HELP_GREEN.h*.5f);
    float gap=(s->halfWidth*.6f+fabsf((float)ART_SPRITES[s->sprite].dx))*scale_of_player(g)+hw+3;
    int side=g->player.facing;
    if(px+side*gap<hw||px+side*gap>480-hw)side=-side;
    float x=fminf(480-hw,fmaxf(hw,px+side*gap)),y=fminf(272-hh,fmaxf(HUD_H+hh,py-hh));
    image(ART_HELP_GREEN,x,y,CLASSIC_SCALE,1,RGBA(255,255,255,alpha));
    prey_portrait(g,i,x,y-classic_y(.5f),CLASSIC_SCALE,alpha);
}

static void classic_warnings(const Game *g){
    for(int i=0;i<MAX_FISH;i++){
        const Fish *f=&g->fish[i];
        if(!f->active)continue;
        const Group *a=&g->level->groups[f->group];
        if(a->kind!=TAIL&&a->kind!=BOSS)continue;
        float x=f->pos.x-g->camX,y=f->pos.y-g->camera;
        float sy=water_top(g,1)+f->pos.y*.6f;
        if((modern_hud(g)?sy<0||sy>272:y<0||y>VIEW_H)||(x>0&&x<WIDTH))continue;
        if((x<=0&&f->pos.facing<0)||(x>=WIDTH&&f->pos.facing>0))continue;
        image(ART_DANGER,x<=0?14:466,fminf(260,fmaxf(HUD_H+12,sy)),CLASSIC_SCALE,1,WHITE);
    }
}

static void classic_meter(float x,float y,float width,float fill,unsigned color){
    if(fill<=0)return;
    if(fill>1)fill=1;
    Frame r=ART_METER;
    quad(r.page,r.x,r.y,r.w*fill,r.h,hud_x(x),hud_y(y),hud_x(width*fill),hud_y(8),color);
}

/* Each seven bites adds one complete layer to the three superimposed
   FRENZY! strings in gamehud.xml. Fade the last letter as the chain expires. */
static unsigned chain_color(const Game *g,int i){
    int layer=(i<g->streak)+(i+7<g->streak);
    int opacity=51+102*layer;
    if(layer&&i+1+7*(layer-1)==g->streak&&g->chain<6)
        opacity-=17*(6-g->chain);
    return layer==2?RGBA(255,26,9,opacity):layer==1?
           RGBA(10,217,0,opacity):RGBA(255,255,255,opacity);
}
static void classic_chain(const Game *g){
    const char *text="FRENZY!";
    float x=classic_x(260);
    for(int i=0;i<7;i++){
        const ClassicGlyph *ch=&ART_FRENZY_GLYPHS[(int)text[i]];
        char letter[]={text[i],0};
        classic_frenzy(x,classic_y(82),0,CLASSIC_SCALE,chain_color(g,i),letter);
        x+=ch->advance*CLASSIC_SCALE;
    }
}

#include "modern_hud.h"

static void hud(const Game *g){
    const Stage *s=g->level;
    int mode=stage_mode(g);
    int modern=modern_hud(g);
    char buf[32];
    int progress=s->bonus?g->caught:g->food;
    if(modern)modern_panels(g,progress);
    else classic_strip(ART_HUD,0,0);
    classic_prey(g);
    /* Extend the PC wells (43205E and 432123) by the same amounts as the
       packed background. Growth markers follow the new fill length. */
    if(!modern)classic_meter(GROWTH_X,58,GROWTH_W,(float)progress/s->goal,WHITE);
    if(!modern&&!s->bonus)for(int i=0;i<2;i++){
        float x=hud_x(GROWTH_X+(float)GROWTH_W*s->threshold[i]/s->goal);
        image(ART_MARKER,x,hud_y(72),CLASSIC_SCALE,1,WHITE);
    }
    if(!modern&&ability_kind(g)!=DC_NONE){
        float ready=(float)g->charge/MAX_CHARGE;
        classic_meter(435+HUD_GROWTH_EXTRA,62,102+HUD_SCORE_EXTRA,ready,ready<.5f?RGBA(255,28,28,255):WHITE);
    }

    if(g->score>=1000000)snprintf(buf,sizeof buf,"%d,%03d,%03d",g->score/1000000,
                                 g->score/1000%1000,g->score%1000);
    else if(g->score>=1000)snprintf(buf,sizeof buf,"%d,%03d",g->score/1000,g->score%1000);
    else snprintf(buf,sizeof buf,"%d",g->score);
    if(modern)modern_digits(429,17,2,64,buf);
    else classic_score(hud_right(550),hud_y(14),2,CLASSIC_SCALE,WHITE,buf);
    int mult=g->mult*(g->doubleScore?2:1);
    if(mult>1){
        snprintf(buf,sizeof buf,"%dX",mult);
        if(modern)modern_digits(456,17,1,19,buf);
        else classic_frenzy(hud_right(597),hud_y(8),1,.72f*CLASSIC_SCALE,WHITE,buf);
    }
    if(g->timed&&!modern)
        image(ART_LIFE_PLUG,hud_right(543+48),hud_y(49+15),CLASSIC_SCALE,1,WHITE);
    if(!g->timed){
        snprintf(buf,sizeof buf,"%02d",g->lives);
        if(modern)modern_digits(461,36,1,14,buf);
        else classic_info(hud_right(598),hud_y(54),0,CLASSIC_SCALE,WHITE,buf);
    }
    if(mode!=DC_TICKETS&&(g->timed||s->bonus||mode==DC_SURVIVAL)){
        int sec=(g->timeLeft+HZ-1)/HZ;
        image(ART_TIMER,classic_x(331.5f),classic_y(458),CLASSIC_SCALE,1,RGBA(255,255,255,217));
        /* Match the 0.6-second warning in hudsplats.xml to the timer sound. */
        int elapsed=sec*HZ-g->timeLeft;
        if(sec>0&&sec<=10&&elapsed<18){
            float t=elapsed/18.f;
            image(ART_TIMER_SPLAT,classic_x(285+t*.6f),classic_y(458-24*t),
                  CLASSIC_SCALE*(1.1f+.4f*t),1,RGBA(255,255,255,(int)(255*(1-t))));
        }
        snprintf(buf,sizeof buf,"%d:%02d",sec/60,sec%60);
        if(modern)modern_digits(classic_x(341),259,1,44,buf);
        else classic_score(classic_x(341),classic_y(444),1,CLASSIC_SCALE,WHITE,buf);
    }
    if(mode==DC_TICKETS){
        image(ART_COUNTER,classic_x(583.5f),classic_y(456.5f),CLASSIC_SCALE,1,RGBA(255,255,255,217));
        if(g->timed)snprintf(buf,sizeof buf,"Caught %d",g->caught);
        else snprintf(buf,sizeof buf,"Tickets %d",ticket_count(g));
        float size=fminf(.65f,53.f/classic_width(ART_PARA_GLYPHS,buf));
        classic_info14(classic_x(583.5f),classic_y(456.5f)-10*size,1,size,WHITE,buf);
    }else if(s->bonus){
        image(ART_COUNTER,classic_x(583.5f),classic_y(456.5f),CLASSIC_SCALE,1,RGBA(255,255,255,217));
        snprintf(buf,sizeof buf,"%02d",g->caught);
        if(modern)modern_digits(classic_x(553),258,1,21,buf);
        else classic_score(classic_x(553),classic_y(442),1,CLASSIC_SCALE,WHITE,buf);
        classic_small(classic_x(583),classic_y(447),1,CLASSIC_SCALE,WHITE,"of");
        snprintf(buf,sizeof buf,"%02d",(int)s->goal);
        if(modern)modern_digits(classic_x(613),258,1,21,buf);
        else classic_score(classic_x(613),classic_y(442),1,CLASSIC_SCALE,WHITE,buf);
    }
    if(g->boost)image(ART_SPEED[0],hud_right(615),classic_y(110),CLASSIC_SCALE/.6f,1,WHITE);
    if(g->doubleScore)image(ART_2X[0],hud_right(575),classic_y(110),CLASSIC_SCALE/.6f,1,WHITE);
    if(modern)modern_chain(g);
    else classic_chain(g);
    if(water_scene(g)==PLAY){classic_warnings(g);classic_tip(g);}
}
