#pragma once
#include "achievements.h"
/* These screens share the desktop coordinates of the corresponding XML
   base layouts. Classic helpers keep original pixel aspect and glyph bearings. */
#define CX classic_x
#define CY classic_y
#define UI CLASSIC_SCALE
static void paragraph(int x,int y,int align,const char *text){
    classic_info14(CX(x),CY(y),align,UI,WHITE,text);
}
static void heading(int x,int y,const char *text){
    classic_text(CX(x),CY(y),1,UI,WHITE,text);
}
static void format_time(char *buf,int ticks){
    int sec=(ticks+HZ-1)/HZ;
    snprintf(buf,24,"%d:%02d",sec/60,sec%60);
}
#include "presentation.h"
static void map_back_prompt(void){
    if(language>0){classic_counter(428,254,1,"Back to Menu");return;}
    quad(ART_COUNTER.page,ART_COUNTER.x,ART_COUNTER.y,ART_COUNTER.w,ART_COUNTER.h,
         393,242,CY(107*1.25f),CY(45),RGBA(255,255,255,230));
    classic_info(431,247,1,UI,WHITE,"Back to Menu");
}
static void map_screen(const Game *g,float fraction){
    int choose=g->scene==SELECT_STAGE;
    int n=g->selected;
    if(n<1||n>stage_count(g))return;
    /* The expansion has ten off-map coordinates. Travel the Deluxe chart
       twice and keep the absolute stage number and title on both legs. */
    int pin=(n-1)%STAGES+1;
    int from=g->mapFrom>0?(g->mapFrom-1)%STAGES+1:0;
    MapView v=map_view(&map_camera,pin,from,g->mapTicks+fraction,choose);
    /* A replay does not relock later pins as the selector becomes a loading map. */
    unsigned reached=g->timed||g->unlocked[0]<(unsigned)n?(unsigned)n:g->unlocked[0];
    classic_map(pin,reached-(n-pin),v,choose);
    char buf[96];
    const Stage *stage=stage_at(n);
    const char *title=stage?stage->title:"";
    Frame bar=ART_MAP_BAR;
    quad(bar.page,bar.x,bar.y,bar.w,bar.h,138,246,204,18,WHITE);
    if(language>0&&!g->expanded){
        char name[200];
        snprintf(name,sizeof name,"%s %d: %s",translation("Stage","Stage"),n,numbered("stage",n,title));
        if(choose){
            localized(240,248,1,190,14,12,WHITE,name);
            map_back_prompt();
        }else{
            localized(MAP_HEADING_X+1,45,1,130,15,12,INK,lookup("Next up:"));
            localized(MAP_HEADING_X,44,1,130,15,12,WHITE,lookup("Next up:"));
            localized(MAP_HEADING_X+1,61,1,130,45,12,INK,name);
            localized(MAP_HEADING_X,60,1,130,45,12,WHITE,name);
            localized(240,248,1,190,14,12,WHITE,lookup("Loading..."));
        }
        return;
    }
    if(choose){
        if(g->expanded)snprintf(buf,sizeof buf,"Stage %d/%d: %s",n,DC_STAGES,title);
        else snprintf(buf,sizeof buf,"Stage %d: %s",n,title);
        float size=fminf(.75f,192.f/classic_width(ART_PARA_GLYPHS,buf));
        classic_info14(240,g->expanded?255-10*size:247,1,size,WHITE,buf);
        map_back_prompt();
    }else{
        int width=classic_width(ART_PARA_GLYPHS,title);
        float size=fminf(.7f,130.f/fmaxf(1,width));
        if(g->expanded)snprintf(buf,sizeof buf,"Stage %d/%d\n%s",n,DC_STAGES,title);
        else snprintf(buf,sizeof buf,"Next up: Stage %d\n%s",n,title);
        classic_info14(MAP_HEADING_X+1,46,1,size,INK,buf);
        classic_info14(MAP_HEADING_X,45,1,size,WHITE,buf);
        classic_info14(240,247,1,.75f,WHITE,"Loading...");
    }
}
static void stage_intro_content(const Game *g){
    char buf[80];
    const Stage *s=g->level;
    classic_info_frame();
    if(g->expanded){expanded_intro(g);return;}
    if(language>0){international_intro(g);return;}
    snprintf(buf,sizeof buf,"Stage %d: %s",g->stage,s->title);
    classic_info(CX(320),CY(96),1,UI,WHITE,buf);
    paragraph(320,122,1,s->tagline);
    paragraph(120,164,0,s->intro);
    /* Stage 17 places two Fury bubbles beside the indented instructions. */
    paragraph(g->stage==17?145:120,242,0,s->advice);
    classic_extras(g->stage);
    /* The other four characters have separate extraButtonCaption text.
       Andy's caption is already part of the original button. */
    switch(g->stage){
    case 9:paragraph(492,174,0,s->name);break;
    case 17:paragraph(492,165,0,s->name);break;
    case 25:paragraph(497,174,0,"J.D.");break;
    case 33:paragraph(490,178,0,s->name);break;
    }
    if(g->timed&&!s->bonus){
        paragraph(330,343,2,"New Time Added:");
        format_time(buf,s->seconds*HZ);paragraph(340,343,0,buf);
        paragraph(330,365,2,"Total Time Attack Clock:");
        format_time(buf,g->timeLeft);paragraph(340,365,0,buf);
    }else paragraph(320,343,1,s->objective[g->timed]);
}
/* Xbox stageCompleteBase.xml and achievements.xml share this backdrop. */
static void result_frame(void){
    classic_background();
    if(has_award_art())image(ART_RESULT_FRAME,240,136,UI*1.15f/.5f,1,RGBA(255,255,255,230));
    else image(ART_INFOFRAME,240,136,UI*1.15f/.75f,1,RGBA(255,255,255,230));
}
static const float result_scale=.8f;
static void shell_button(int x,int y,int focus,const char *text,int results){
    int wide=has_award_art();
    Frame r=wide?ART_RESULT_BUTTON[!!focus]:ART_BUTTON[!!focus];
    float cx=wide?roundf(CX(x)):CX(x),cy=wide?floorf(CY(y))+.5f:CY(y);
    float scale=wide?1:UI,width=r.w*scale;
    image(r,cx,cy,scale,1,WHITE);
    if(!results){shell_label(cx,cy,width,text);return;}
    /* Keep the enlarged caption inside the narrower Deluxe shell too. */
    if(language>0){
        localized(roundf(cx),roundf(cy)-7,1,width-14,14,14,RGBA(22,57,54,255),translation(text,text));
    }else{
        float size=fminf(result_scale,(width-14)/classic_width(ART_BUTTON_GLYPHS,"End Game"));
        classic_button_text(cx-size,cy-14.5f*size,1,size,WHITE,text);
    }
}
/* Xbox stageStartBase and stageCompleteBase share both labels and positions. */
static void stage_buttons(const Game *g){
    shell_button(165,435,g->choice==0,"Continue",g->scene==CLEARED);
    shell_button(490,435,g->choice==1,"End Game",g->scene==CLEARED);
}
static void stage_intro(const Game *g,float fraction){
    if(stage_mode(g)==DC_CHALLENGE){
        /* The expansion uses a fish as its start button on infoFrame2..10.
           Leave the actual map chooser and automatic loading map separate. */
        if(!dc_challenge_image(g,fraction)){
            /* Keep the same controls if a panel read fails mid-run. */
            stage_intro_content(g);
            Frame bar=ART_MAP_BAR;
            quad(bar.page,bar.x,bar.y,bar.w,bar.h,138,246,204,18,WHITE);
            classic_info14(240,247,1,.75f,WHITE,"Continue");
        }
        map_back_prompt();
        return;
    }
    stage_intro_content(g);
    stage_buttons(g);
}
static void results_heading(int y,int title,unsigned color,const char *text){
    if(language>0){
        int size=title?20:18;
        localized(240,y+3,1,300,size+1,size,color,translation(text,text));
    }else classic_text(240,y,1,title?.74f:.66f,color,text);
}
static void results_row(int y,const char *label,const char *value){
    /* A fixed gutter keeps the counters still as digits roll in. */
    if(language>0){
        localized(254,y,2,166,18,16,WHITE,translation(label,label));
        localized(262,y,0,130,18,16,WHITE,value);
    }else{
        classic_info14(254,y,2,result_scale,WHITE,label);
        classic_info(262,y-2,0,result_scale,WHITE,value);
    }
}
static void results_total(float y,const char *label,const char *value){
    if(language>0){
        char row[128];
        snprintf(row,sizeof row,"%s %s",translation(label,label),value);
        localized(240,y,1,300,18,16,WHITE,row);
        return;
    }
    /* Center the label and value together, keeping their original fonts. */
    const float scale=result_scale,gap=7;
    float label_w=classic_width(ART_PARA_GLYPHS,label)*scale;
    float value_w=classic_width(ART_INFO_GLYPHS,value)*scale;
    float x=240-(label_w+gap+value_w)*.5f;
    classic_info14(x,y,0,scale,WHITE,label);
    classic_info(x+label_w+gap,y-2,0,scale,WHITE,value);
}
static void results_clock(int bonus,int ticks){
    char value[24];
    format_time(value,ticks);
    results_total(bonus?203:116,"Time Attack Clock:",value);
}
static void food_summary(int y,const char *label,int bank,int rank){
    char value[16];
    snprintf(value,sizeof value,"%d",bank);
    results_total(y,label,value);
    if(rank<0)return;
    if(language>0)localized(240,y+17,1,300,16,16,WHITE,numbered("rank",rank+1,""));
    else classic_info14(240,y+16,1,result_scale,WHITE,copy.ranks[rank]);
}
static void results_count(float x,int count){
    if(count<0)return; /* The tally hasn't revealed this column yet. */
    char value[16];
    snprintf(value,sizeof value,"%d",count);
    /* The five-column layout leaves 50 pixels per catch. */
    float scale=fminf(result_scale,46.f/classic_width(ART_INFO_GLYPHS,value));
    classic_info(x,93,1,scale,WHITE,value);
}
static void results_fact(unsigned index,unsigned color){
    results_heading(142,0,color,"Fun Fact");
    if(language>0){
        localized(240,167,1,300,56,14,color,numbered("fact",index+1,""));
        return;
    }
    /* Existing English banks wrap at 52 characters, regardless of pixel width.
       Reuse the full panel and leave the original text intact for later visits. */
    char text[sizeof copy.facts[0]];
    snprintf(text,sizeof text,"%s",copy.facts[index]);
    for(char *p=text;*p;p++)if(*p=='\n')*p=' ';
    /* Four lines fit at the same size as three with a 14-pixel baseline step. */
    float scale=fit_paragraph(text,308,66,result_scale);
    float y=165;
    for(char *line=text,*next;line;line=next){
        next=strchr(line,'\n');
        if(next)*next++=0;
        classic_info14(240,y,1,scale,color,line);
        y+=17.5f*scale;
    }
}
static void results_screen(const Game *g){
    char buf[96];
    const Stage *s=g->level;
    ResultTally tally=result_tally(g);
    result_frame();
    results_heading(34,1,WHITE,"STAGE COMPLETE!");
    if(!s->bonus){
        const signed char *order=prey_order(g);
        for(int col=0;col<4;col++){
            int i=order[col];
            if(i<0||i>=s->count)break;
            const Group *a=&s->groups[i];
            if(a->sprite>SPR_TUNA)continue;
            float x=tally_x(tally.columns,col);
            prey_portrait(g,i,x,81,UI,255);
            results_count(x,tally.count[col]);
        }
        float last=tally_x(tally.columns,tally.columns);
        image(ART_SPRITES[g->timed?SPR_TIME:SPR_STAR].frames[0],last,81,UI/.6f,1,WHITE);
        results_count(last,tally.count[tally.columns]);
        if(tally.fact>=0){
            int alpha=tally.fact>=12?255:tally.fact*255/12;
            results_fact(g->seed%51,RGBA(255,255,255,alpha));
        }
    }else{
        snprintf(buf,sizeof buf,"%d/%d",g->caught,(int)s->goal);
        int pearls=0;
        for(int i=0;i<s->count;i++)if(s->groups[i].limited&&
            (s->groups[i].kind==OYSTER||s->groups[i].kind==FAST_OYSTER))pearls=1;
        results_row(69,pearls?"Pearls Eaten:":"Fish Eaten:",buf);
        snprintf(buf,sizeof buf,"%d %%",tally.percent);
        results_row(90,"Percent Complete:",buf);
        results_heading(110,0,WHITE,g->bonusPoints?"Time Bonus!":"No Time Bonus");
        format_time(buf,tally.seconds*HZ);
        results_row(139,"Time Remaining:",buf);
        snprintf(buf,sizeof buf,"%d",tally.bonus);
        results_row(159,"Time Bonus:",buf);
        snprintf(buf,sizeof buf,"%d",tally.score);
        results_row(179,"Score:",buf);
    }
    if(g->timed && tally.clock>=0){
        results_clock(s->bonus,tally.clock);
    }else if(!g->timed){
        food_summary(s->bonus?203:110,"Food Bank:",tally.bank,
                     tally.rank?profile_food_rank(g->foodBank):-1);
    }
    if(!s->bonus)for(int col=0;col<=tally.columns;col++)
        tally_chomp(g->menuTicks-TALLY_START-col*TALLY_GAP,tally_x(tally.columns,col));
    stage_buttons(g);
}
static void saver_screen(const Game *g){
    classic_info_frame();
    heading(320,106,"Aquarium");
    caption(240,95,1,240,20,15,WHITE,"Unlocked",g->saver==5?"All six scenes unlocked!":"New scene unlocked!");
    classic_info(240,128,1,.8f,GOLD,copy.saverName[g->saver]);
    caption(240,162,1,227,17,14,WHITE,"View","Select - Aquarium");
    caption(240,183,1,227,17,12,WHITE,"Browse","Left / Right - change scene      Circle - back");
    classic_button(CX(313),CY(424.5f),1,"Done");
}
static void pause_screen(const Game *g){
    classic_popup();heading(320,84,"Game Paused");
    classic_button(240,108,g->choice==0,"Resume");
    classic_button(240,179,g->choice==1,"End Game");
}
static void option_selector(int y,int selected,const char *label,const char *value){
    /* Fixed columns keep the arrows still while switching languages. */
    unsigned color=selected?GOLD:WHITE;
    if(language>0){
        localized(216,y-8,2,78,17,15,color,label);
        localized(230,y-8,1,10,17,15,color,"<");
        localized(273,y-8,1,72,17,15,color,value);
        localized(316,y-8,1,10,17,15,color,">");
    }else{
        classic_text(216,y-10,2,UI,color,label);
        classic_text(230,y-10,1,UI,color,"<");
        classic_text(273,y-10,1,UI,color,value);
        classic_text(316,y-10,1,UI,color,">");
    }
}
static void options_screen(const Game *g){
    classic_popup();heading(320,78,"Game Options");
    static const char *labels[OPT_HUD]={"Sound","Music","Help Bubbles"};
    int state[OPT_HUD]={!g->muteEffects,!g->muteMusic,!g->hideHelp};
    int rows=g->hudAvailable+(g->languages>1);
    for(int i=0;i<OPT_HUD;i++){
        int y=rows==2?77+26*i:rows==1?81+31*i:86+41*i;
        int selected=g->option==i;
        classic_text(264,y-10,2,UI,selected?GOLD:WHITE,labels[i]);
        image(ART_CHECK[state[i]*2+selected],284,y,UI,1,WHITE);
    }
    if(g->hudAvailable)
        option_selector(rows==2?155:174,g->option==OPT_HUD,"HUD",modern_hud(g)?"Modern":"Classic");
    if(g->languages>1){
        /* Existing FFT3 banks store the language name, not the row label. */
        static const char *const names[LANGUAGE_COUNT]={
            "Language","Langue","Sprache","Lingua","Idioma","言語","언어","語言"
        };
        option_selector(rows==2?181:174,g->option==OPT_LANGUAGE,
                        names[language>0?language:0],translation("Language","English"));
    }
    classic_small_button(240,216,g->option==OPT_DONE,"Done");
    classic_info12(290,231,0,UI,WHITE,"PSP 0.6.6");
}
/* ach_1..12 in the English XBLA string pack. The requirements fit one
   line on the handheld. Use the game's own frame, fonts and navigation. */
static const struct { const char *name,*goal; } award_text[ACH_COUNT]={
    {"10 Hours","Play for a total of 10 hours."},
    {"Andy Champion","Complete Andy's stages (1-8)."},
    {"Leon Champion","Complete Leon's stages (9-16)."},
    {"Eddie Champion","Complete Eddie's stages (17-24)."},
    {"J.D. Champion","Complete J.D.'s stages (25-32)."},
    {"Orville Champion","Complete Orville's stages (33-40)."},
    {"Complete Time Attack","Finish all 40 stages in Time Attack."},
    {"Shark Eater","Eat 1,000 sharks."},
    {"Starfish bubbles","Collect 1,000 starfish bubbles."},
    {"Points Champion","Score 300,000 points in one game."},
    {"Food bank","Reach 40,000 in the Food Bank."},
    {"Frenzy Fanatic","Earn the highest Food Bank rank."}
};
static void award_progress(const Game *g,const unsigned best[2],int id,char buf[64]){
    if(g->expanded){strcpy(buf,"Original game only");return;}
    if(g->awards.mask&(1u<<id)){
        strcpy(buf,"Unlocked");
        return;
    }
    unsigned n=g->unlocked[0]>g->unlocked[1]?g->unlocked[0]:g->unlocked[1];
    switch(id){
    case ACH_HOURS:{
        unsigned seconds=g->awards.ticks/HZ;
        snprintf(buf,64,"%u:%02u:%02u / 10:00:00",seconds/3600,seconds/60%60,seconds%60);
        break;
    }
    case ACH_TIMED:snprintf(buf,64,"%u / 40 stages",g->unlocked[1]-1);break;
    case ACH_SHARKS:snprintf(buf,64,"%u / 1,000",g->awards.sharks);break;
    case ACH_STARS:snprintf(buf,64,"%u / 1,000",g->awards.stars);break;
    case ACH_POINTS:snprintf(buf,64,"%u / 300,000",top_score(g,best));break;
    case ACH_BANK:snprintf(buf,64,"%d / 40,000",g->foodBank);break;
    case ACH_FANATIC:snprintf(buf,64,"%d / 9,000",g->foodBank);break;
    default:{
        int done=(int)n-1-(id-ACH_ANDY)*8;
        snprintf(buf,64,"%d / 8 stages",done<0?0:done>8?8:done);
    }
    }
}
static void achievements_screen(const Game *g,const unsigned best[2],int notice){
    int id=notice>=0?notice:g->awardPage;
    int icons=has_award_art();
    char buf[64];
    result_frame();
    if(language>0){
        const char *name=numbered("a",id+1,award_text[id].name);
        const char *goal=numbered("d",id+1,award_text[id].goal);
        if(notice>=0){
            heading(320,96,"Congratulations!");
            localized(240,82,1,234,20,12,WHITE,lookup("Earned"));
            image(ART_AWARD_ICON[id],240,125,.9f,1,WHITE);
            localized(240,152,1,240,18,14,GOLD,name);
            localized(240,173,1,233,36,11,WHITE,goal);
            shell_button(318,410,1,"Continue",0);
        }else{
            heading(320,68,"Achievements");
            int total=0;
            for(int i=0;i<ACH_COUNT;i++){
                int got=(g->awards.mask>>i)&1;
                total+=got;
                image(ART_AWARD_ICON[i],240+(i-5.5f)*24,91,i==id?.56f:.39f,1,
                      got||i==id?WHITE:RGBA(120,140,160,180));
            }
            snprintf(buf,sizeof buf,g->directorsCutInstalled?"Original Game   %d / 12":"%d / 12",total);
            classic_info14(240,60,1,.67f,WHITE,buf);
            localized(240,112,1,240,19,14,WHITE,name);
            localized(240,134,1,240,30,11,WHITE,goal);
            award_progress(g,best,id,buf);
            char *stages=strstr(buf," stages");if(stages)*stages=0;
            classic_info(240,166,1,.67f,WHITE,buf);
            classic_small_button(151,211,0,"<");
            classic_button(240,211,1,"Done");
            classic_small_button(329,211,0,">");
        }
        return;
    }
    if(notice>=0){
        heading(320,96,"Congratulations!");
        classic_info14(240,CY(144),1,.72f,WHITE,translation("Earned","Achievement unlocked!"));
        if(icons)image(ART_AWARD_ICON[id],240,123,1,1,WHITE);
        classic_info(240,icons?154:121,1,.8f,WHITE,award_text[id].name);
        classic_info14(240,icons?179:152,1,.72f,WHITE,award_text[id].goal);
        shell_button(318,410,1,"Continue",0);
        return;
    }
    int total=0;
    for(int i=0;i<ACH_COUNT;i++)total+=(g->awards.mask>>i)&1;
    heading(320,68,"Achievements");
    snprintf(buf,sizeof buf,g->directorsCutInstalled?"Original Game   %d of 12 unlocked":"%d of 12 unlocked",total);
    classic_info14(240,60,1,.67f,WHITE,buf);
    if(icons)for(int i=0;i<ACH_COUNT;i++){
        unsigned color=(g->awards.mask&(1u<<i))||i==id?WHITE:RGBA(120,140,160,180);
        image(ART_AWARD_ICON[i],240+(i-5.5f)*24,91,i==id?.56f:.39f,1,color);
    }
    if(!icons){
        snprintf(buf,sizeof buf,"%d / 12",id+1);
        classic_info(240,84,1,.72f,WHITE,buf);
    }
    classic_info(240,113,1,.8f,WHITE,award_text[id].name);
    classic_info14(240,138,1,.72f,WHITE,award_text[id].goal);
    award_progress(g,best,id,buf);
    classic_info(240,162,1,.7f,WHITE,buf);
    classic_small_button(151,211,0,language>0?"<":"< Prev");
    classic_button(240,211,1,"Done");
    classic_small_button(329,211,0,language>0?">":"Next >");
}
static void scores_screen(const Game *g){
    int page=g->scorePage;
    char buf[64];
    classic_background();
    if(g->expanded)classic_text(240,7,1,.45f,GOLD,"Director's Cut");
    heading(320,48,page?"Time Attack":"Normal Mode");
    for(int i=0;i<PROFILE_ROWS;i++){
        const ScoreEntry *row=&g->profile->table[page][i];
        float y=54+i*14;
        snprintf(buf,sizeof buf,"%d.",i+1);
        classic_info(132,y,2,UI,WHITE,buf);
        classic_info(141,y,0,UI,WHITE,row->name);
        snprintf(buf,sizeof buf,"%u",row->score);
        classic_info(362,y,2,UI,WHITE,buf);
    }
    food_summary(196,"Food Bank Total:",g->foodBank,profile_food_rank(g->foodBank));
    classic_small_button(240,245,1,"Done");
    classic_small_button(343,245,0,language>0?">":"Next >");
    classic_small_button(137,245,0,language>0?"<":"< Prev");
}
static void game_over(const Game *g){
    classic_background();
    classic_frenzy(CX(320),CY(160),1,UI,WHITE,"GAME OVER");
    if(!g->timed&&g->continues){
        char buf[48];
        snprintf(buf,sizeof buf,"Continues Left: %d",g->continues);
        if(language>0){
            char count[160];snprintf(count,sizeof count,"%s %d",translation("Continues",""),g->continues);
            localized(240,125,1,240,16,14,WHITE,count);
        }else classic_info(CX(320),CY(220),1,UI,WHITE,buf);
        classic_button(CX(220),CY(349.5f),g->choice==1,"Quit");
        classic_button(CX(420),CY(349.5f),g->choice==0,"Continue");
    }else classic_button(CX(320),CY(349.5f),1,"OK");
}
static void game_won(const Game *g){
    classic_info_frame();
    fireworks(g->menuTicks);
    if(g->expanded){
        char total[32];snprintf(total,sizeof total,"%d / %d",DC_STAGES,DC_STAGES);
        heading(320,92,"CONGRATULATIONS!!!");
        classic_text(240,103,1,.62f,GOLD,"Director's Cut");
        heading(320,245,g->timed?"Time Attack":"Normal Mode");
        classic_info(240,171,1,.72f,WHITE,total);
        classic_button(CX(313),CY(424.5f),1,"Done");
        return;
    }
    if(language>0){
        heading(320,92,"CONGRATULATIONS!!!");
        localized(240,91,1,242,40,14,WHITE,lookup("Win"));
        if(g->timed)localized(240,133,1,243,28,12,WHITE,lookup("WinTimed"));
        localized(240,172,1,240,22,13,GOLD,lookup("Aquarium"));
        localized(240,196,1,232,17,13,WHITE,lookup("Goal"));
        classic_button(CX(313),CY(424.5f),1,"Done");
        return;
    }
    classic_frenzy(240,CY(92),1,UI,WHITE,"CONGRATULATIONS!!!");
    const char *win=copy.won[0].banner,*timed=copy.won[1].banner;
    classic_info(240,CY(145),1,UI,WHITE,*win?win:"Shark King defeated!\nAll 40 stages complete!");
    if(g->timed)classic_info(240,CY(195),1,UI,WHITE,*timed?timed:"You beat the clock!");
    paragraph(102,230,0,g->timed?"NOW...":"BUT...");
    paragraph(114,251,0,copy.won[g->timed].body);
    classic_button(CX(313),CY(424.5f),1,"Done");
}

static void name_entry(const Game *g){
    char buf[32];
    classic_background();
    heading(320,20,g->timed?"Time Attack":"Normal Mode");
    heading(320,106,"New high score!");
    snprintf(buf,sizeof buf,"%d",g->score);
    classic_score(240,CY(140),1,UI,WHITE,buf);
    caption(240,113,1,235,17,12,WHITE,"Edit","D-pad - edit your name      X - Done");
    image(ART_NAME_ENTRY,CX(321),CY(274.5f),UI,1,WHITE);
    /* Keep each character's advance fixed. Blanking a wide glyph used to
       shift the entire name twice per blink. Use the same font for spaces. */
    int width=0;
    for(int i=0;g->playerName[i];i++)
        width+=ART_INFO_GLYPHS[classic_char(ART_INFO_GLYPHS,g->playerName[i])].advance;
    float x=240-width*.5f*UI;
    for(int i=0;g->playerName[i];i++){
        int c=classic_char(ART_INFO_GLYPHS,g->playerName[i]);
        float advance=ART_INFO_GLYPHS[c].advance*UI;
        if(c!=' ' || i==g->cursor){
            char letter[]={c==' '?'-':(char)c,0};
            unsigned color=i==g->cursor?(g->menuTicks%24<15?GOLD:MINT):WHITE;
            classic_info(x+advance*.5f,148,1,UI,color,letter);
        }
        x+=advance;
    }
    classic_button(240,CY(389.5f),1,"Done");
}
static void water_screen(const Game *g,float f){
    ocean(g,f);
    hud(g);
    float left=-.6f*lerp(g->oldX,g->camX,f);
    float top=water_top(g,f);
    reward_effects(g,f);
    for(int i=0;i<POPUPS;i++){
        const Popup *p=&g->pops[i];
        if(p->ticks>0)classic_points((int)(left+.6f*p->x),(int)(top+.6f*p->y),p->points,p->ticks);
    }
    if(water_scene(g)==CLEARING&&g->clearTimer>45){
        const char *msg=g->failed?"SORRY!":g->level->bonus&&!g->bonusPoints?"TIME UP!":
                        g->mermaidTime?"PERFECT":"STAGE\nCLEAR!";
        classic_frenzy(240,CY(strchr(msg,'\n')?220:245),1,.95f,WHITE,msg);
        float t=4*HZ-g->clearTimer+f;
        int inset=water_inset(g);
        sceGuScissor(0,inset,480,272-inset);
        for(int j=0;j<32;j++){
            float x=(j*71)%480+6*sinf(j+.1f*t);
            image(ART_BUBBLE,x,286+((j*43)%126)-t*(3+j%6),.3f+.13f*(j%5),1,WHITE);
        }
        sceGuScissor(0,0,480,272);
    }else if(water_scene(g)==PLAY){
        if(g->noticeTicks)classic_frenzy(240,113,1,UI,WHITE,g->notice);
    }
}
#undef UI
#undef CX
#undef CY
