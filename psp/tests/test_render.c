/* Host check of the real render_frame path against the installed GU prototypes.
   Link with section GC to omit device-only render_init and render_end. */
#include <assert.h>
#include <unistd.h>
#include "savedata.h"
#include "../src/render.c"

static Vertex vertices[2];
static int top,bottom,drawn,saw_hud,bubbles;
static float fish_x[2];
static float tip_left,tip_right;
static int title_mode=-1,letters,checks,focused;
static int portraits,hud_test,strips,meters,markers,plug;
static float previous_right;
static int watch_chomp=-1,words,opacity;
static float word_x,word_y,word_width;
static int inspect_screen,icons,shells,highlight,links,link_glyphs[3];
static float shell_top;
static const char *shell_text;
static int watching,quads,localized_glyphs,title_row;
static int total_y,rank_letters,checking_fact,fact_heading,fact_body;
static int checking_bonus,bonus_rows,bonus_labels,bonus_values,bonus_shells;
static float count_x;
static int splash_limit,language_row,language_letters;
static int title_logos,subtitle_letters;
static int expanded_title,expanded_menu,expanded_buttons[2];
static int expansion_scene,timers,counters;
static int map_scene,challenge,panel_card,panel_back,panel_bar;
static ChallengeView panel_view;
static unsigned panel_strips;
static const char *back_caption;
static int water_test,panels_drawn,life_panel,classic_strip_count,clip_seen;
static const char *bar_caption;
static int guide,diagram_width,lcd,guide_bg;
static unsigned action_labels;
static Vertex link_bounds[3][2];
static int starts_at(Frame r,const Vertex *a){
    return active==r.page && a->u==r.x && a->v==r.y;
}
static int full_shell(const Vertex *a,int focus){
    return starts_at(has_award_art()?ART_RESULT_BUTTON[focus]:ART_BUTTON[focus],a);
}
static int on_sheet(Frame r,const Vertex *a){
    return active==r.page && a->u>=r.x && a->u<r.x+r.w && a->v>=r.y && a->v<r.y+r.h;
}
static void check_bonus_glyph(const Vertex *a){
    if(active!=ART_PAGES && !on_sheet(ART_PARA_FONT,a) && !on_sheet(ART_INFO_FONT,a) &&
       !on_sheet(ART_MENU_FONT,a) && !on_sheet(ART_BUTTON_FONT,a))return;
    float h=a[1].y-a->y;
    if(a->y>=225){
        int side=a->x>240;
        float cx=classic_x(side?490:165);
        float half=has_award_art()?ART_RESULT_BUTTON[0].w*.5f:ART_BUTTON[0].w*CLASSIC_SCALE*.5f;
        assert(a->x>=cx-half+3 && a[1].x<=cx+half-3);
        assert(a->y>=233 && a[1].y<=260 && h>=(language>0?13.99f:21.f));
        bonus_shells|=1<<side;
        return;
    }
    /* Stage title, two catch rows, bonus heading, three score rows and total. */
    static const int lines[]={34,69,90,110,139,159,179,203};
    int row=0;
    while(row<7 && a->y>=lines[row+1]-3)row++;
    assert(a->x>=83 && a[1].x<=397 && a->y>=lines[row]-3 && a[1].y<=224);
    assert(row==7 || a[1].y<=lines[row+1]+1);
    bonus_rows|=1<<row;
    if(row==0 || row==3){
        assert(h>=(language>0?(row?17.99f:19.99f):(row?27.f:30.f)));
    }else{
        assert(h>=(language>0?15.99f:17.59f));
        if(row==7)return;
        if(a->x<258){
            assert(a[1].x<=257);
            bonus_labels|=1<<row;
        }else{
            assert(language>0 || h>=22.39f);
            bonus_values|=1<<row;
        }
    }
}

static void check_challenge_quad(const Vertex *a){
    if(active==DC_SWIMMERS && a->u==260 && a->v==1){
        /* The instruction card stays screen-sized on its chosen side. */
        assert(a[1].u==502 && a[1].v==139 && panel_strips);
        assert(a->x==(panel_view.right?232:6) && a->y==panel_view.cardY);
        assert(a[1].x==a->x+242 && a[1].y==panel_view.cardY+138);
        panel_card++;
    }else if(active==DC_BACKGROUND || active==DC_SWIMMERS){
        /* The 640x480 chart crosses a texture boundary at source x=384.
           The first texel of each sheet is reserved for edge filtering. */
        int second=active==DC_SWIMMERS;
        int i=((int)a->u-1)/32;
        assert(i>=0 && i<(second?8:12) && a->u==1+32*i && a[1].u==a->u+32);
        assert(a->v==0 && a[1].v==480 && !panel_card);
        if(second)i+=12;
        assert(fabsf(a->x-(i*32*panel_view.zoom-panel_view.left))<.001f);
        assert(fabsf(a[1].x-a->x-32*panel_view.zoom)<.001f);
        assert(fabsf(a->y+panel_view.top)<.001f && fabsf(a[1].y-a->y-480*panel_view.zoom)<.001f);
        assert(!(panel_strips&(1u<<i)));
        panel_strips|=1u<<i;
    }else{
        if(starts_at(ART_MAP_BAR,a))panel_bar++;
        if(starts_at(ART_COUNTER,a)){
            assert(a->x==(language>0?388:393) && a->y==(language>0?241:242));
            assert(a[1].x<=480 && a[1].y<=272);
            panel_back++;
            back_caption=language>0?lookup("Back to Menu"):"Back to Menu";
            assert(back_caption && *back_caption);
        }else if(panel_back && *back_caption){
            while(*back_caption==' ')back_caption++;
            assert(a->x>=388 && a->y>=240 && a[1].x<=480 && a[1].y<=272);
            if(language>0){
                const Letter *ch=next_letter(&back_caption);
                assert(ch && active==ART_PAGES && a->u==ch->u && a->v==ch->v);
            }else{
                const ClassicGlyph *ch=&ART_INFO_GLYPHS[(unsigned char)*back_caption++];
                assert(active==ART_INFO_FONT.page);
                assert(a->u==ART_INFO_FONT.x+ch->u && a->v==ART_INFO_FONT.y+ch->v);
            }
        }
    }
}

void sceGuScissor(int x,int y,int w,int h){
    /* Row 272 in draw buffer A aliases row zero of display buffer B. */
    assert(x==0 && w==480 && y>=0 && h>0 && y+h<=272);
    top=y;bottom=y+h;
    if(water_test && !clip_seen)clip_seen=y+1;
}
void *sceGuGetMemory(int size){
    assert(size==(int)sizeof vertices);
    return vertices;
}
void sceGuDrawArray(int prim,int type,int count,const void *indices,const void *data){
    assert(prim==GU_SPRITES && (type&GU_TRANSFORM_2D) && count==2 && !indices && data==vertices);
    const Vertex *a=vertices;
    if(watching){
        if(checking_bonus)check_bonus_glyph(a);
        if(splash_limit){
            Frame paragraph=ART_PARA_FONT;
            if(active==ART_PAGES || (active==paragraph.page &&
                a->u>=paragraph.x && a->u<paragraph.x+paragraph.w &&
                a->v>=paragraph.y && a->v<paragraph.y+paragraph.h))
                assert(a[1].y<=splash_limit);
        }
        if(language_row && last_color==GOLD){
            assert(a->x>=136 && a[1].x<=324 && a->y>=163 && a[1].y<=195);
            language_letters++;
        }
        if(count_x){
            assert(a->x>=count_x-25 && a[1].x<=count_x+25);
            assert(a->y>=92 && a[1].y<=115 && a[1].y-a->y>=22.39f);
        }
        if(total_y||checking_fact){
            float h=a[1].y-a->y;
            /* Keep the ink inside the bamboo frame and above the shells. */
            assert(a->x>=83 && a[1].x<=397 && a[1].y<=(total_y==196?229:224));
            if(total_y && a->y>=total_y+14){
                assert(a[1].y<=total_y+33 && h>=(language>0?15.99f:17.59f));
                rank_letters++;
            }else if(total_y){
                assert(a->y>=total_y-3 && a[1].y<=total_y+21 && h>=(language>0?15.99f:17.59f));
            }else if(a->y<164){
                assert(a->y>=141 && a[1].y<=169 && h>=(language>0?17:26));
                fact_heading++;
            }else{
                assert(h>=(language>0?11.5f:17.59f));
                fact_body++;
            }
        }
        if(map_scene||challenge)assert(!full_shell(a,0) && !full_shell(a,1));
        if(challenge)check_challenge_quad(a);
        if(water_test){
            if(starts_at(modern_growth,a)||starts_at(modern_score,a))panels_drawn++;
            if(starts_at(modern_life,a))life_panel++;
            if(starts_at(ART_HUD,a))classic_strip_count++;
            if(starts_at(ART_TIMER,a))timers++;
            if(starts_at(ART_COUNTER,a))counters++;
        }
        if(expansion_scene && active==ART_PARA_FONT.page &&
           a->u>=ART_PARA_FONT.x && a->u<ART_PARA_FONT.x+ART_PARA_FONT.w &&
           a->v>=ART_PARA_FONT.y && a->v<ART_PARA_FONT.y+ART_PARA_FONT.h){
            if(expansion_scene==SELECT_STAGE && a->y>240){
                while(*bar_caption==' ')bar_caption++;
                assert(*bar_caption && a->x>=138 && a[1].x<=342 && a->y>=246 && a[1].y<=264);
                const ClassicGlyph *ch=&ART_PARA_GLYPHS[classic_char(ART_PARA_GLYPHS,*bar_caption++)];
                assert(a->u==ART_PARA_FONT.x+ch->u && a->v==ART_PARA_FONT.y+ch->v);
            }
            if(expansion_scene==INTRO && !challenge)
                assert(a->x>=99 && a[1].x<=381 && a->y>60 && a[1].y<=220);
        }
        if(title_row && starts_at(ART_GLASS,a) && a->y==122){
            int side=a->x>240;
            assert(expanded_title && language>0 && a->x==170+78*side && a[1].y==184);
            expanded_buttons[side]++;
        }
        if(title_row)for(int k=0;k<4;k++)if(starts_at(ART_EXPANDED[k],a)){
            int side=a->x>240;
            assert(expanded_title && language<=0 && k==2*side+(expanded_menu==7+side));
            assert(a->x==170+78*side && a->y==122 && a[1].x==232+78*side && a[1].y==184);
            assert(a[1].u-a->u==62 && a[1].v-a->v==62 && last_color==WHITE);
            expanded_buttons[side]++;
        }
        if(title_row && starts_at(ART_LOGO,a)){
            assert(a->x+a[1].x==480 && a->y>=0 && a[1].y<55);
            title_logos++;
        }
        if(title_row && last_color==GOLD && active==ART_MENU_FONT.page &&
           a->u>=ART_MENU_FONT.x && a->u<ART_MENU_FONT.x+ART_MENU_FONT.w &&
           a->v>=ART_MENU_FONT.y && a->v<ART_MENU_FONT.y+ART_MENU_FONT.h){
            const char text[]="Director'sCut"; /* Spaces do not draw a quad. */
            assert(subtitle_letters<(int)sizeof text-1);
            const ClassicGlyph *glyph=&ART_MENU_GLYPHS[(int)text[subtitle_letters++]];
            assert(glyph->w && a->u==ART_MENU_FONT.x+glyph->u && a->v==ART_MENU_FONT.y+glyph->v);
            assert(a->x>=190 && a[1].x<=290 && a->y>=36 && a[1].y<=57);
        }
        if(title_row && starts_at(ART_COUNTER,a)){
            int column=title_row-1;
            assert(column<3 && a->x==40+160*column && a[1].x==120+160*column);
            title_row++;
        }
        if(guide){
            assert(!starts_at(ART_LOGO,a));
            if(starts_at(copy.languages?ART_GUIDE_BG:ART_POPUP,a)){
                assert(a->x==12&&a->y==8&&a[1].x==468&&a[1].y==264);
                guide_bg++;
            }
            if(active==ART_HANDHELD.page&&a->v==ART_HANDHELD.y&&a->u==ART_HANDHELD.x+diagram_width){
                assert(a->x==90+diagram_width && a->y==54 && a[1].y==204);
                diagram_width+=(int)(a[1].x-a->x);
            }
            if(starts_at(ART_MAIN_BG,a)){
                assert(a->x==164 && a->y==85 && a[1].x==316 && a[1].y==171);
                lcd++;
            }
            Frame font=ART_INFO_FONT;
            if(last_color==WHITE && (active==ART_PAGES ||
                (active==font.page && a->u>=font.x && a->u<font.x+font.w &&
                 a->v>=font.y && a->v<font.y+font.h))){
                /* The nine annotations stay clear of the console in all locales. */
                float cx=(a->x+a[1].x)*.5f,cy=(a->y+a[1].y)*.5f;
                if(cy>38 && cy<64)action_labels|=cx<225?1:2;
                if(cy>73 && cy<171){
                    assert(a[1].x<95 || a->x>383);
                    action_labels|=cx<110?4:cy<100?8:cy<146?16:32;
                }
                if(cy>210 && cy<229)action_labels|=cx<180?64:cx<300?128:256;
            }
        }
        assert(active>=0&&active<=ART_PAGES+(expansion_scene?2:0));
        for(int i=0;i<2;i++){
            assert(isfinite(a[i].x)&&isfinite(a[i].y));
            assert(a[i].u>=0&&a[i].u<=512&&a[i].v>=0&&a[i].v<=512);
        }
        if(active==ART_PAGES){
            assert(a[0].x>=0 && a[1].x<=480 && a[0].y>=0 && a[1].y<=272);
            localized_glyphs++;
        }
        assert(++quads<1800);
        return;
    }
    if(inspect_screen){
        if(inspect_screen==TITLE+1){
            Frame font=ART_INFO_FONT;
            if(starts_at(ART_COUNTER,a)){
                assert(links<3 && last_color==RGBA(255,255,255,230));
                memcpy(link_bounds[links++],a,sizeof vertices);
            }else if(links && active==font.page && a->u>=font.x && a->u<font.x+font.w &&
                     a->v>=font.y && a->v<font.y+font.h){
                int i=links-1;
                assert(a[0].x>=link_bounds[i][0].x && a[1].x<=link_bounds[i][1].x);
                assert(a[0].y>=link_bounds[i][0].y && a[1].y<=link_bounds[i][1].y);
                if(last_color==RGBA(0,255,255,255))highlight|=1<<i;
                else assert(last_color==WHITE);
                link_glyphs[i]++;
            }
            return;
        }
        assert(a[0].x>=0 && a[1].x<=480);
        /* The zoomed bamboo frame extends slightly past the top and bottom. */
        if(!starts_at(ART_RESULT_FRAME,a)&&!starts_at(ART_INFOFRAME,a))
            assert(a[0].y>=0 && a[1].y<=272);
        int dialog=inspect_screen==INTRO+1 || inspect_screen==CLEARED+1;
        for(int i=0;i<2;i++){
            if(full_shell(a,i)){
                if(dialog){
                    assert(shells<2 && (!shell_text || !*shell_text));
                    shell_text=!shells?"Continue":"End Game";
                    float center=(a[0].x+a[1].x)*.5f;
                    Frame normal=has_award_art()?ART_RESULT_BUTTON[0]:ART_BUTTON[0];
                    float scale=has_award_art()?1.f:CLASSIC_SCALE;
                    assert(a[1].u-a->u==normal.w && a[1].v-a->v==normal.h);
                    assert(fabsf(a[1].x-a->x-normal.w*scale)<.01f);
                    assert(fabsf(a[1].y-a->y-normal.h*scale)<.01f);
                    assert(fabsf(center-classic_x(shells?490:165))<1);
                    if(!shells)shell_top=a->y;
                    assert(a->y==shell_top && a->y>=225);
                    if(inspect_screen==CLEARED+1)
                        assert(fabsf((a[0].y+a[1].y)*.5f-classic_y(435))<1);
                }
                if(i)highlight|=1<<shells;
                shells++;
            }
        }
        for(int i=0;i<ACH_COUNT;i++)if(starts_at(ART_AWARD_ICON[i],a))icons++;
        if(dialog){
            assert(!starts_at(ART_COUNTER,a));
            assert(!starts_at(ART_SMALL_BUTTON[0],a)&&!starts_at(ART_SMALL_BUTTON[1],a));
            Frame font=ART_BUTTON_FONT;
            if(shell_text && active==font.page && a->u>=font.x && a->u<font.x+font.w &&
               a->v>=font.y && a->v<font.y+font.h){
                while(*shell_text==' ')shell_text++;
                assert(*shell_text);
                const ClassicGlyph *ch=&ART_BUTTON_GLYPHS[(unsigned char)*shell_text++];
                assert(a->u==font.x+ch->u && a->v==font.y+ch->v);
            }
        }
        return;
    }
    if(watch_chomp>=0){
        Frame r=ART_CHOMP[watch_chomp];
        if(active==r.page && a[0].u==r.x && a[0].v==r.y){
            assert(!saw_hud && top==HUD_H && bottom==272);
            assert(a[0].x>=0 && a[1].x<=480 && a[0].y>=HUD_H && a[1].y<=272);
            words++;
            opacity=last_color>>24;
            word_width=a[1].x-a[0].x;
            word_x=(a[1].x+a[0].x)/2;
            word_y=(a[1].y+a[0].y)/2;
        }
    }
    if(portraits){
        /* All tier groups fit between the ends of the new growth well.
           A lock bubble may cover its portrait, but adjacent fish cannot. */
        assert(a[0].x>=44 && a[1].x<=270 && a[0].y>=0 && a[1].y<=32);
        if(active!=ART_HUD_BUBBLE.page || a[0].u!=ART_HUD_BUBBLE.x || a[0].v!=ART_HUD_BUBBLE.y){
            assert(a[0].x>=previous_right-.01f);
            previous_right=a[1].x;
        }
    }
    if(hud_test){
        if(active==ART_HUD.page && a[0].v==ART_HUD.y && a[0].u==ART_HUD.x+strips){
            assert(a[0].x==strips && a[1].x==strips+32 && a[0].y==0 && a[1].y==48);
            assert(last_color==WHITE);
            strips+=32;
        }else if(active==ART_METER.page && a[0].u==ART_METER.x && a[0].v==ART_METER.y){
            int ability=meters++;
            assert(fabsf(a[0].x-(ability?336:45))<1 && fabsf(a[1].x-(ability?422:269))<1);
            assert(fabsf(a[0].y-(ability?35:33))<1 && fabsf(a[1].y-(ability?40:38))<1);
        }else if(active==ART_MARKER.page && a[0].u==ART_MARKER.x && a[0].v==ART_MARKER.y){
            float x=(a[0].x+a[1].x)/2;
            assert(x>=44 && x<=270);
            markers++;
        }else if(active==ART_LIFE_PLUG.page && a[0].u==ART_LIFE_PLUG.x && a[0].v==ART_LIFE_PLUG.y){
            assert(a[0].x>=422 && a[0].x<430 && a[1].x>=470 && a[1].x<=480);
            plug++;
        }
        return;
    }
    if(title_mode>=0){
        Frame font=ART_PARA_FONT;
        if((title_mode<2||title_mode>=7) && active==font.page && a[0].u>=font.x && a[0].v>=font.y &&
           a[0].u<font.x+font.w && a[0].v<font.y+font.h){
            int right=title_mode==1||title_mode==8;
            assert(a[0].x>=(right?320:0) && a[1].x<=(right?480:160));
            assert(a[0].y>=0 && a[1].y<=272);
            assert(a[1].y-a[0].y>=.84f*(a[1].v-a[0].v));
            letters++;
        }
        for(int i=0;i<4;i++){
            Frame box=ART_CHECK[i];
            if(active==box.page&&a[0].u==box.x&&a[0].v==box.y){
                checks++;focused+=i%2;
            }
        }
        return;
    }
    if(active==ART_HELP_GREEN.page && a[0].u==ART_HELP_GREEN.x && a[0].v==ART_HELP_GREEN.y){
        assert(a[0].x>=0 && a[1].x<=480 && a[0].y>=HUD_H && a[1].y<=272);
        tip_left=a[0].x;tip_right=a[1].x;
    }
    if(active==ART_HUD_BUBBLE.page && a[0].u==ART_HUD_BUBBLE.x && a[0].v==ART_HUD_BUBBLE.y)
        bubbles++;
    for(int i=0;i<2;i++){
        Frame r=ART_SPRITES[SPR_MINNOW].frames[i];
        if(active!=r.page || a[0].u!=r.x || a[0].v!=r.y)continue;
        assert(!saw_hud && top==HUD_H && bottom==272);
        int edge=i?bottom:top;
        assert(a[0].y<edge && a[1].y>edge);
        fish_x[i]=a[0].x;
        drawn|=1<<i;
    }
    if(active==ART_HUD.page && a[0].u==ART_HUD.x && a[0].v==ART_HUD.y){
        assert(drawn==3 && top==0 && bottom==272);
        assert(a[0].y==0 && a[1].y==HUD_H);
        saw_hud=1;
    }
}
int sceGuStart(int mode,void *commands){assert(mode==GU_DIRECT && commands);return 0;}
void sceGuClear(int flags){assert(flags==GU_COLOR_BUFFER_BIT);}
void sceGuEnable(int state){(void)state;}
void sceGuDisable(int state){assert(state!=GU_SCISSOR_TEST);}
void sceGuColor(unsigned color){(void)color;}
void sceGuTexImage(int level,int w,int h,int stride,const void *data){
    assert(!level && w==512 && h==512 && stride==512 && data);
}
int sceGuFinish(void){return 0;}
int sceGuSync(int mode,int what){assert(!mode && !what);return 0;}
int sceDisplayWaitVblankStart(void){return 0;}
void *sceGuSwapBuffers(void){return NULL;}

static void frame(Game *g,float t){
    words=drawn=saw_hud=0;
    render_frame(g,t,(unsigned[]){0,0},0,0);
    assert(saw_hud && top==0 && bottom==272);
}

static void check_chomps(Game g){
    assert(sizeof ART_CHOMP/sizeof *ART_CHOMP==9 && sizeof ART_CHOMP_FX/sizeof *ART_CHOMP_FX==9);
    g.chompCount=1;
    for(int i=0;i<9;i++){
        watch_chomp=i;
        g.chomps[0]=(Chomp){400,186.667f,.5f,0,i};
        g.scene=PLAY;
        g.ticks=0;frame(&g,0);
        assert(words==1 && opacity==255 && fabsf(word_width-.3f*ART_CHOMP[i].w)<.01f);
        assert(fabsf(word_x-240)<.01f && fabsf(word_y-160)<.01f);
        g.ticks=1;frame(&g,0);
        assert(fabsf(word_y-154.7333f)<.01f);
        g.ticks=8;frame(&g,0);
        assert(opacity==255 && fabsf(word_width-ART_CHOMP[i].w)<.01f && fabsf(word_y-138.4f)<.01f);
        g.ticks=12;frame(&g,.5f);
        assert(words==1 && opacity<255 && opacity>127 && fabsf(word_y-138.4f)<.01f);
        g.ticks=i<6?14:15;frame(&g,0);
        assert(words==1);
        frame(&g,.75f);
        assert(!words);
        g.ticks=6;g.scene=PAUSE;g.chomps[0].drift=1;
        frame(&g,0);
        float frozen=word_x;
        frame(&g,.9f);
        assert(words==1 && frozen>240 && word_x==frozen);
        g.chomps[0].x=g.chomps[0].y=g.chomps[0].drift=0;
        frame(&g,1);
        assert(words==1 && word_x==ART_CHOMP[i].w*.5f && word_y==HUD_H+ART_CHOMP[i].h*.5f);
    }
    watch_chomp=-1;
    puts("PASS: all nine bite graphics, rise, stop, scale, fade, lifetime, pause and HUD clipping");
}

static void check_title(void){
    Game g={.scene=TITLE,.menuTicks=HZ};
    for(int menu=0;menu<4;menu++)for(int off=0;off<2;off++){
        g.directorsCutInstalled=menu>=2;
        g.menu=title_mode=menu<2?menu:menu+5;g.hideHelp=off;
        letters=0;
        render_frame(&g,.5f,(unsigned[]){0,0},0,0);
        assert(off?letters==0:letters>40);
    }
    g.scene=OPTIONS;g.menu=title_mode=2;
    for(g.hudAvailable=0;g.hudAvailable<=1;g.hudAvailable++)
    for(g.option=0;g.option<OPT_COUNT;g.option++){
        if(g.option==OPT_HUD&&!g.hudAvailable)continue;
        if(g.option==OPT_LANGUAGE && g.languages<=1)continue;
        checks=focused=0;
        render_frame(&g,.5f,(unsigned[]){0,0},0,0);
        assert(checks==3 && focused==(g.option<OPT_HUD));
    }
    title_mode=-1;
    puts("PASS: enlarged title hints stay clear of buttons, Help Bubbles toggle, three checkboxes and Done");
}

static void inspect_menu(Game *g,int screen){
    icons=links=shells=highlight=0;
    memset(link_glyphs,0,sizeof link_glyphs);
    inspect_screen=screen+1;
    render_frame(g,.5f,(unsigned[]){244900,81200},0,0);
    inspect_screen=0;
}
static void check_stage_buttons(Game *g,int stages){
    int briefings=0;
    g->menuTicks=400;g->newAwards=0;
    for(int n=1;n<=stages;n++)for(int timed=0;timed<2;timed++){
        g->stage=n;g->level=stage_at(n);g->timed=timed;g->choice=0;
        assert(g->level);
        for(int cleared=0;cleared<2;cleared++){
            Scene scene=cleared?CLEARED:INTRO;
            if(!cleared && stage_mode(g)==DC_CHALLENGE)continue;
            if(!cleared)briefings++;
            g->scene=scene;
            for(int side=0;side<2;side++){
                shell_text=NULL;
                inspect_menu(g,scene);
                assert(shells==2 && highlight==(1<<side) && shell_text && !*shell_text);
                game_step(g,(Pad){.press=side?PREV:NEXT});
                assert(g->scene==scene && g->choice==1-side);
            }
        }
    }
    printf("PASS: %d Stage Complete screens and %d standard briefings, matching full-size shells, Continue left, End Game right, both focus states\n",stages*2,briefings);
}
static void check_results_and_awards(void){
    assert(load_presentation("dist/FeedingFrenzy/type.bin"));
    assert(sizeof ART_AWARD_ICON/sizeof *ART_AWARD_ICON==ACH_COUNT);
    Game g={.scene=TITLE,.unlocked={18,1},.foodBank=6520};
    for(g.menu=0;g.menu<7;g.menu++){
        inspect_menu(&g,TITLE);
        assert(links==3 && link_glyphs[0]==8 && link_glyphs[1]==12 && link_glyphs[2]==7);
        assert(highlight==(g.menu>=4?1<<(g.menu-4):0));
        assert(link_bounds[0][0].y>232 && link_bounds[0][1].y<=272);
        for(int i=1;i<3;i++){
            assert(link_bounds[0][0].y==link_bounds[i][0].y && link_bounds[0][1].y==link_bounds[i][1].y);
            assert(link_bounds[i-1][1].x<link_bounds[i][0].x && link_bounds[i][1].x<=480);
        }
    }
    for(int id=0;id<ACH_COUNT;id++){
        g.scene=ACHIEVEMENTS;g.awardPage=id;g.newAwards=0;
        inspect_menu(&g,ACHIEVEMENTS);
        assert(icons==(has_award_art()?ACH_COUNT:0));
        g.scene=CLEARED;g.newAwards=1u<<id;
        inspect_menu(&g,ACHIEVEMENTS);
        assert(icons==!!has_award_art() && shells==1 && highlight==1);
    }
    check_stage_buttons(&g,STAGES);
    puts("PASS: Controls, Achievements and Credits centered at 80, 240, 400, 12 gallery pages and notices");
}
static void check_map(void){
    MapCamera cam={0};
    for(int i=1;i<=STAGES;i++){
        float now=10*i;
        MapView a=map_view(&cam,i,0,now,1);
        MapView b=map_view(&cam,i,0,now+4.5f,1);
        MapView c=map_view(&cam,i,0,now+9,1);
        assert(c.x==ART_MAP_POS[i-1][0] && c.y==ART_MAP_POS[i-1][1]);
        assert(b.x==(a.x+c.x)/2 && b.y==(a.y+c.y)/2);
        assert(c.left>=0 && c.left+480<=640*MAP_ZOOM);
        assert(c.top>=0 && c.top+272<=480*MAP_ZOOM);
        float x=c.x*MAP_ZOOM-c.left,y=c.y*MAP_ZOOM-c.top;
        assert(x>16 && x<464 && y>17 && y<225 && (x>210 || y>115));
        /* Heading clears all five active portraits, even on short displays. */
        static const int portrait_x[]={136,248,396,511,457};
        assert(portrait_x[(i-1)/8]*MAP_ZOOM-c.left>MAP_HEADING_X+65);
        char title[96];
        snprintf(title,sizeof title,"Stage %d: %s",i,stage_at(i)->title);
        int w=0;
        for(const char *p=title;*p;p++){
            const ClassicGlyph *ch=&ART_PARA_GLYPHS[classic_char(ART_PARA_GLYPHS,*p)];
            w+=ch->w?ch->advance:5;
        }
        assert(w*.75f<=196);
    }
    /* Wrap from 40 to 1, then immediately reverse partway through. */
    map_view(&cam,1,0,410,1);
    MapView moving=map_view(&cam,1,0,413,1);
    MapView reversed=map_view(&cam,40,0,413,1);
    assert(moving.x==reversed.x && moving.y==reversed.y);
    assert(moving.x>ART_MAP_POS[0][0] && moving.x<ART_MAP_POS[39][0]);
    cam=(MapCamera){0};
    assert(map_view(&cam,2,1,0,0).x==ART_MAP_POS[0][0]);
    assert(map_view(&cam,2,1,22,0).x==ART_MAP_POS[1][0]);
}
static unsigned hud_pixel(int x,int y){
    return pages[ART_HUD.page][(ART_HUD.y+y)*512+ART_HUD.x+x];
}
static void check_hud(void){
    assert(ART_HUD.w==480 && ART_HUD.h==48);
    for(int y=0;y<48;y++)for(int x=0;x<480;x++)assert(hud_pixel(x,y)>>12==15);
    for(int x=45;x<=268;x++)assert(hud_pixel(x,35)==0xf000);
    for(int x=336;x<=421;x++)assert(hud_pixel(x,37)==0xf000);
    /* Joins in the original gradient should differ by at most one RGBA4444
       step per channel. Exclude the jagged black outline of the score. */
    const int joins[]={138,227,374,402};
    for(int i=0;i<4;i++)for(int y=0;y<48;y++){
        if(i>=2 && y>=4 && y<=27)continue;
        for(int x=joins[i]-1;x<=joins[i]+1;x++)for(int k=0;k<12;k+=4){
            int a=(hud_pixel(x,y)>>k)&15,b=(hud_pixel(x-1,y)>>k)&15;
            assert(a-b>=-1 && a-b<=1);
        }
    }
    hud_test=1;
    for(int n=1;n<=STAGES;n++)for(int timed=0;timed<=1;timed++){
        const Stage *s=stage_at(n);
        Game g={.stage=n,.level=s,.scene=CLEARING,.timed=timed,.lives=99,.score=9999999,
                .doubleScore=1,.mult=3,.food=s->goal,.caught=s->goal,.charge=MAX_CHARGE};
        strips=meters=markers=plug=0;
        begin();hud(&g);end();
        assert(strips==480 && meters==1+(n>=9) && markers==(s->bonus?0:2) && plug==timed);
    }
    hud_test=0;
    puts("PASS: 480x48 HUD shading, growth and ability wells, markers and life cover in both modes");
}
static void check_art(void){
    assert(read_file("dist/FeedingFrenzy/art.bin",pages,ART_PAGES*sizeof pages[0]));
    for(int k=0;k<4;k++){
        Frame b=ART_EXPANDED[k];
        assert(b.page<ART_PAGES && b.x>=2 && b.y>=2 && b.x+64<=512 && b.y+64<=512);
        for(int y=-2;y<64;y++)for(int x=-2;x<64;x++)
            assert(!pages[b.page][(b.y+y)*512+b.x+x]);
    }
    prepare_bubbles();
    for(int k=0;k<4;k++){
        Frame b=ART_EXPANDED[k];
        int label=0,mode=0;
        for(int y=0;y<62;y++)for(int x=0;x<62;x++){
            unsigned texel=pages[b.page][(b.y+y)*512+b.x+x];
            /* The glass and hover halo are identical to their respective
               originals at the same 62-pixel draw width. */
            int dx=x*2-61,dy=y*2-61;
            if(dx*dx+dy*dy>=47*47){
                Frame original=ART_MAIN_BUTTON[k];
                float scale=62.f/original.w;
                int pad=roundf(31-.5f*original.h*scale);
                int blank=y<pad || y+.5f>=pad+scale*original.h;
                assert(texel==(blank?0:bubble_sample(original,(x+.5f)/scale-.5f,(y+.5f-pad)/scale-.5f)));
            }
            if((texel>>12)<13 || x<11 || x>50)continue;
            int red=texel&15,blue=(texel>>8)&15;
            if((k&1)?red<blue+2:blue<red+2)continue;
            if(y>=15&&y<=28)label++;
            if(y>=31&&y<=48)mode++;
        }
        assert(label>120);
        assert(mode>65);
    }
    puts("PASS: expanded button contours and glow match both originals in both states");
    check_hud();
    Frame r=ART_INFOFRAME;
    int clear=0;
    for(int y=0;y<r.h;y++)for(int x=0;x<r.w;x++){
        int alpha=pages[r.page][(r.y+y)*512+r.x+x]>>12;
        if(!alpha)clear++;
        if((!x||x==r.w-1)&&(!y||y==r.h-1))assert(!alpha);
    }
    assert(clear>r.w*r.h/6 && clear<r.w*r.h/4);
    assert(sizeof ART_MAIN_BUTTON/sizeof(Frame)==8);
    Fish shell={.shellPhase=CLOSING};
    const int closing[]={0,1,3,4};
    for(int t=3;t>=0;t--){
        shell.timer=t;
        int index=oyster_frame(&shell);
        assert(index==closing[t] && index<ART_SPRITES[SPR_OYSTER].count);
    }
    Game treasure={.stage=18,.level=stage_at(18),.taken={5,7,11,13}};
    assert(portrait_count(&treasure,0)==12 && portrait_count(&treasure,2)==11 &&
           portrait_count(&treasure,3)==13);
    for(int stage=1;stage<=STAGES;stage++){
        const Stage *s=stage_at(stage);
        Game g={.stage=stage,.level=s,.fury=HZ};
        unsigned counted=0;
        for(int k=0;k<4&&ART_PREY[stage-1][k]>=0;k++){
            unsigned mask=portrait_groups(&g,ART_PREY[stage-1][k]);
            assert(mask && !(counted&mask));
            counted|=mask;
        }
        for(int tier=0;tier<3;tier++){
            g.tier=tier;
            int last=-1,locked=0;
            for(int slot=0;slot<4;slot++){
                int i=ART_PREY[stage-1][slot];
                if(i<0)break;
                assert(i<s->count);
                const Group *a=&s->groups[i];
                int skin=ART_SKIN[stage-1][i];
                assert(a->sprite<=SPR_TUNA && art_skin_hud(skin,a->sprite).w>0);
                assert(art_skin_animation(skin,a->sprite)->count>0);
                if(a->kind==PUFFER)assert(art_skin_animation(skin,SPR_PUFF)->count==6);
                int rank=prey_tier(s,a);
                assert(rank>=last);
                last=rank;
                locked+=!edible(&g,&(Fish){.group=i});
            }
            portraits=1;previous_right=0;
            begin();bubbles=0;classic_prey(&g);end();
            portraits=0;
            assert(bubbles==locked);
            if(stage%8==1){
                g.tipTicks=12;
                for(int dir=-1;dir<=1;dir+=2)for(int x=100;x<=700;x+=30){
                    g.player=(Body){.x=x,.y=35,.facing=dir};
                    tip_left=tip_right=-1;
                    begin();classic_tip(&g);end();
                    float half=s->halfWidth*.6f*scale_of_player(&g);
                    assert(tip_left>=0 && (tip_right<x*.6f-half||tip_left>x*.6f+half));
                }
            }
        }
    }
}
static void check_scene(Game *g,Scene scene){
    g->scene=scene;
    Game before=*g;
    quads=localized_glyphs=0;
    guide=scene==CONTROLS;
    title_row=scene==TITLE;
    expanded_title=g->directorsCutInstalled;expanded_menu=g->menu;
    expansion_scene=g->expanded?scene:0;
    map_scene=scene==MAP||scene==SELECT_STAGE;
    challenge=scene==INTRO && stage_mode(g)==DC_CHALLENGE;
    water_test=scene==PLAY||scene==PAUSE;
    checking_bonus=scene==CLEARED && g->level->bonus;
    bonus_rows=bonus_labels=bonus_values=bonus_shells=0;
    panels_drawn=life_panel=classic_strip_count=clip_seen=0;
    timers=counters=panel_card=panel_back=panel_bar=0;
    panel_strips=0;
    if(challenge)panel_view=challenge_view(g,.5f);
    expanded_buttons[0]=expanded_buttons[1]=0;
    title_logos=subtitle_letters=0;
    diagram_width=lcd=guide_bg=action_labels=0;
    render_frame(g,.5f,(unsigned[]){201,18},0,0);
    if(checking_bonus){
        int stats=(1<<1)|(1<<2)|(1<<4)|(1<<5)|(1<<6);
        assert(bonus_rows==255 && bonus_labels==stats && bonus_values==stats && bonus_shells==3);
        checking_bonus=0;
    }
    if(water_test){
        int modern=modern_hud(g),mode=stage_mode(g);
        assert(panels_drawn==2*modern && classic_strip_count==!modern);
        assert(life_panel==(modern&&!g->timed));
        assert(clip_seen==(modern?1:HUD_H+1));
        assert(timers==(mode!=DC_TICKETS&&(g->timed||g->level->bonus||mode==DC_SURVIVAL)));
        assert(counters==(g->level->bonus||mode==DC_TICKETS));
        water_test=0;
    }
    if(scene==TITLE){
        assert(title_row==4 && title_logos==1);
        assert(subtitle_letters==(g->directorsCutInstalled?13:0));
        for(int i=0;i<2;i++)
            assert(expanded_buttons[i]==(expanded_title?1+(language>0 && expanded_menu==7+i):0));
    }
    if(guide)assert(guide_bg==1 && lcd==1 && diagram_width==300 && action_labels==511);
    if(challenge){
        assert(panel_view.left>=0 && panel_view.left<=640*panel_view.zoom-480);
        assert(panel_view.top>=0 && panel_view.top<=480*panel_view.zoom-272);
        unsigned visible=0;
        for(int i=0;i<20;i++){
            float x=i*32*panel_view.zoom-panel_view.left;
            if(x<480 && x+32*panel_view.zoom>=0)visible|=1u<<i;
        }
        assert(panel_strips==visible && panel_card==1 && panel_back==1 && !*back_caption);
    }
    assert(!memcmp(&before,g,sizeof *g));
    assert(quads>12);
    if(language>0 && (scene==INTRO||scene==TITLE||scene==CLEARED||scene==CREDITS||scene==SPLASH))
        assert(localized_glyphs>(challenge?0:3));
}
static void check_result_text(void){
    /* The last slot is the star or timer. Unrevealed slots stay blank. */
    const int counts[]={-1,0,12,345,9999};
    for(int i=0;i<5;i++){
        count_x=tally_x(4,i);
        quads=0;
        begin();results_count(count_x,counts[i]);end();
        assert(quads==i);
    }
    count_x=0;
    for(int bonus=0;bonus<=1;bonus++){
        total_y=bonus?203:116;
        for(int seconds=0;seconds<=59999;seconds+=59999){
            quads=0;
            begin();results_clock(bonus,seconds*HZ);end();
            assert(quads>4);
        }
    }
    for(int scores=0;scores<=1;scores++){
        total_y=scores?196:110;
        for(int rank=-1;rank<21;rank++){
            quads=rank_letters=0;
            begin();food_summary(total_y,scores?"Food Bank Total:":"Food Bank:",FOOD_MAX,rank);end();
            assert(quads-rank_letters>=8 && (rank_letters>0)==(rank>=0));
        }
    }
    total_y=0;
    checking_fact=1;
    for(int i=0;i<51;i++){
        const char *text=language>0?numbered("fact",i+1,""):copy.facts[i];
        int expected=0;
        for(const unsigned char *p=(const unsigned char *)text;*p;p++)
            if(*p!=' ' && *p!='\n' && (*p&0xc0)!=0x80)expected++;
        quads=fact_heading=fact_body=0;
        begin();results_fact(i,WHITE);end();
        assert(fact_heading && expected && fact_body==expected);
    }
    checking_fact=0;
}
static void check_presentation(int legacy_hud){
    const char *path="dist/FeedingFrenzy/type.bin";
    Game g;game_init(&g,4647);
    Profile p;profile_defaults(&p);g.profile=&p;
    records_reset();
    g.modernHud=hud_style_read();
    presentation_start(&g);
    assert(g.scene==SPLASH && g.languages==(has_award_art()?8:1));
    /* A pre-0.6.1 enhanced bank has all eight languages but no HUD panels.
       Require the new art on every page unless testing that specific bank. */
    assert(!legacy_hud || copy.languages==8);
    assert(g.hudAvailable==(copy.languages && !legacy_hud));
    assert(modern_hud(&g)==g.hudAvailable);
    g.unlocked[0]=40;g.menuTicks=1200;g.foodBank=11000;
    g.selected=1;g.saver=2;
    watching=1;
    for(int i=0;i<g.languages;i++){
        g.language=i;g.timed=0;
        if(copy.languages){
            /* Load the actual font page by changing the setting, not by
               preloading the expected translation in the test. */
            assert(!chdir("dist/FeedingFrenzy"));
            g.menu=2;g.option=OPT_LANGUAGE;
            language_row=1;language_letters=0;
            check_scene(&g,OPTIONS);
            language_row=0;
            assert(!chdir("../.."));
            assert(language==i && language_letters>4);
            assert(!!has_modern_art()==!legacy_hud);
            assert(lookup("Language")&&lookup("StartPrompt")&&lookup("Credits")&&lookup("Controls"));
            const char *extra="Expanded";
            while(*extra)assert(next_letter(&extra));
            for(unsigned j=0;j<lang.entries;j++){
                const char *s=lang.text+lang.key[j][1];
                while(*s){
                    if(*s=='\n')s++;
                    else assert(next_letter(&s));
                }
            }
        }
        check_result_text();
        g.languageChosen=0;splash_limit=176;
        check_scene(&g,SPLASH);
        int first_start=quads;
        g.languageChosen=1;splash_limit=153;
        check_scene(&g,SPLASH);
        assert(copy.languages?quads<first_start:quads==first_start);
        splash_limit=0;
        for(int installed=0;installed<=1;installed++){
            g.directorsCutInstalled=installed;
            for(g.menu=0;g.menu<(installed?9:7);g.menu++)check_scene(&g,TITLE);
        }
        g.directorsCutInstalled=0;
        g.menu=2;
        for(g.page=0;g.page<g.creditPages;g.page++)check_scene(&g,CREDITS);
        for(g.page=0;g.page<6;g.page++)check_scene(&g,AQUARIUM);
        for(g.awardPage=0;g.awardPage<12;g.awardPage++)check_scene(&g,ACHIEVEMENTS);
        check_scene(&g,CONTROLS);check_scene(&g,OPTIONS);check_scene(&g,PAUSE);
        check_scene(&g,SCORES);check_scene(&g,ENTRY);check_scene(&g,SAVER);check_scene(&g,DONE);
        for(g.timed=0;g.timed<2;g.timed++)for(int n=1;n<=STAGES;n++){
            g.stage=g.selected=n;g.level=stage_at(n);g.timeLeft=30*HZ;
            check_scene(&g,SELECT_STAGE);check_scene(&g,MAP);
            check_scene(&g,INTRO);
            g.bonusPoints=g.timed && g.level->bonus?1500:0;
            if(g.bonusPoints)g.score=12345678;
            check_scene(&g,CLEARED);
            g.bonusPoints=0;
            if(!i||n==9){
                g.score=12345678;g.lives=99;g.streak=13;g.mult=3;g.doubleScore=2;
                for(int style=0;style<2;style++){
                    g.modernHud=style;
                    check_scene(&g,PLAY);
                    g.pausedFrom=PLAY;check_scene(&g,PAUSE);
                }
                g.modernHud=0;
            }
        }
    }
    assert(!load_language(path,g.languages));
    if(copy.languages)assert(load_language(path,0));
    watching=0;
    puts("PASS: first-run language picker, start-only splash and live Game Options translations");
    puts("PASS: catch counts, Food Bank, 21 ranks, standard and bonus clocks, bonus rows, headings, shells and 51 Fun Facts per language");
    puts(g.hudAvailable?
         "PASS: HUD selection, play and pause, Classic strip, XBLA panels, lives, timers and clipping":
         "PASS: Classic fallback, play and pause, lives, timers and clipping without Xbox HUD artwork");
    printf("PASS: %d language(s), standard and expanded menus, PSP diagram and nine callouts, %d credits page(s), six aquariums, all stages and modes\n",g.languages,g.creditPages);
}
static void check_challenge_pan(Game *g){
    /* Original highlighted button bounds in infoFrame2..10 order.
       Once travel ends, the entire target should be clear of the card. */
    static const short fish[][4]={
        {208,267,63,64},{445,372,91,69},{506,249,79,70},
        {499,135,141,69},{396,78,50,48},{131,225,50,48},
        {354,296,63,64},{445,376,91,69},{215,141,113,69}
    };
    int index=stage_meta(g->stage)->panel-1;
    assert(index>=0 && index<9);
    const short *r=fish[index];
    ChallengeView start=panel_view;
    g->mapTicks=CHART_TRAVEL/2;check_scene(g,INTRO);
    ChallengeView mid=panel_view;
    g->mapTicks=CHART_TRAVEL;check_scene(g,INTRO);
    ChallengeView settled=panel_view;
    assert(start.right==mid.right && mid.right==settled.right);
    assert((mid.left-start.left)*(settled.left-mid.left)>=0);
    assert((mid.top-start.top)*(settled.top-mid.top)>=0);
    assert(mid.left!=start.left || mid.top!=start.top);
    assert(mid.left!=settled.left || mid.top!=settled.top);
    assert(settled.zoom>=1.f && settled.zoom<=MAP_ZOOM && settled.zoom==start.zoom);
    float x=settled.zoom*r[0]-settled.left,y=settled.zoom*r[1]-settled.top;
    assert(x>=(settled.right?0:248) && x+r[2]*settled.zoom<=(settled.right?232:480));
    assert(y>=0 && y+r[3]*settled.zoom<=272);
    g->mapTicks=90;check_scene(g,INTRO);
    assert(settled.left==panel_view.left && settled.top==panel_view.top && settled.right==panel_view.right);
    /* A failed panel read keeps the text prompt and the same Back action. */
    dc_art_stage=0;
    panel_strips=panel_card=panel_back=panel_bar=quads=0;
    begin();stage_intro(g,.5f);end();
    assert(!panel_strips && !panel_card && panel_bar==1 && panel_back==1 && !*back_caption);
}
static void check_expansion(const char *path){
    assert(dlc_load(path) && levels_select(1));
    Profile p;profile_defaults(&p);
    Game g={.expanded=1,.directorsCutInstalled=1,.profile=&p,.unlocked={DC_STAGES,DC_STAGES},
            .charge=MAX_CHARGE,.lives=3,.mult=1,.tipTicks=8,.menuTicks=1000,.hudAvailable=has_modern_art()};
    int groups=0,panels=0;
    watching=1;
    for(int lang=0;lang<(copy.languages?(int)copy.languages:1);lang++){
        if(copy.languages)assert(load_language("dist/FeedingFrenzy/type.bin",lang));
        g.language=lang;
        for(g.timed=0;g.timed<2;g.timed++){
            g.scorePage=g.timed;
            check_scene(&g,SCORES);check_scene(&g,DONE);
            for(int n=1;n<=DC_STAGES;n++){
                const Stage *s=stage_at(n);
                assert(s);
                g.stage=g.selected=n;g.level=s;g.mapFrom=n-1;g.mapTicks=24;
                g.timeLeft=s->seconds*HZ;g.caught=12;
                if(s->count>groups)groups=s->count;
                char caption[96];
                snprintf(caption,sizeof caption,"Stage %d/%d: %s",n,DC_STAGES,s->title);
                bar_caption=caption;
                check_scene(&g,SELECT_STAGE);
                assert(!*bar_caption && map_camera.target==(n-1)%STAGES+1);
                check_scene(&g,MAP);
                g.mapTicks=0;check_scene(&g,INTRO);
                if(!lang && !g.timed && challenge){
                    panels++;
                    check_challenge_pan(&g);
                }
                if(!lang){
                    g.modernHud=1;
                    check_scene(&g,PLAY);
                    g.modernHud=0;
                    check_scene(&g,PLAY);
                    g.taken[s->count-1]=7;
                    assert(portrait_count(&g,s->count-1)>=7);
                    g.taken[s->count-1]=0;
                }
                check_scene(&g,CLEARED);
            }
        }
    }
    assert(groups==60 && panels==9);
    if(copy.languages)assert(load_language("dist/FeedingFrenzy/type.bin",0));
    watching=expansion_scene=0;
    g.language=0;
    check_stage_buttons(&g,DC_STAGES);
    assert(levels_select(0));
    puts("PASS: 80 expanded map captions, briefings and results in both modes, nine zoomed challenge maps with fixed cards and Back, 60 groups, survival timer and catch counter");
}
int main(int argc,char **argv){
    int legacy_hud=argc>1&&!strcmp(argv[1],"--legacy-hud");
    assert(levels_load("dist/FeedingFrenzy/levels.bin"));
    check_title();check_map();check_art();
    check_results_and_awards();
    check_presentation(legacy_hud);
    if(argc>1+legacy_hud)check_expansion(argv[1+legacy_hud]);
    puts("PASS: map bounds, title widths, interrupted pans, frame alpha and HUD unlocks across 40 stages");
    Stage stage={.count=1,.goal=100,.sprite=SPR_ANGEL,.scale={1},
                 .groups={{.sprite=SPR_MINNOW,.scale=1}}};
    Game g={.scene=PLAY,.stage=1,.level=&stage,.hideHelp=1,
            .player={.x=400,.y=200,.oldx=400,.oldy=200,.facing=1}};
    for(int i=0;i<2;i++){
        float y=i?VIEW_H:0;
        g.fish[i]=(Fish){.active=1,.pos={.x=200,.oldx=100,.y=y,.oldy=y,.facing=1}};
    }
    check_chomps(g);
    frame(&g,0);
    float moving=fish_x[0];
    frame(&g,1);
    assert(moving!=fish_x[0]);
    float settled=fish_x[0];
    g.scene=CLEARING;g.clearTimer=4*HZ;
    frame(&g,0);assert(fish_x[0]==settled);
    frame(&g,.5f);assert(fish_x[0]==settled);
    g.scene=PLAY;
    game_step(&g,(Pad){.press=START});
    assert(g.scene==PAUSE);
    frame(&g,0);
    float frozen[2]={fish_x[0],fish_x[1]};
    for(int i=0;i<4;i++){
        game_step(&g,(Pad){.press=i==1?CHANGE:i==3?UP:0});
        assert(g.scene==PAUSE && g.choice==(i==1||i==2));
        frame(&g,i%2?.9f:.1f);
        assert(fish_x[0]==frozen[0] && fish_x[1]==frozen[1]);
    }
    puts("PASS: catch totals, oyster frames, viewport, HUD and stationary fish at pause and timeout");
}
