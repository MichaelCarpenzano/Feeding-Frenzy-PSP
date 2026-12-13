#pragma once
/* Additional screens use the same text, frames and shells as the main game. */
static void caption(float x,float y,int align,float width,float h,float size,unsigned color,
                    const char *key,const char *english){
    if(language>0)
        localized(x,y,align,width,h,size,color,translation(key,english));
    else classic_info14(x,y,align,size/19, color,english);
}
static void opening_screen(const Game *g){
    if(copy.languages)classic_strip(ART_SPLASH,0,0);
    else{
        classic_strip(ART_MAIN_BG,0,0);
        reef_layer(BG_COUNT,0,0,g->menuTicks,1);
        image(ART_LOGO,240,73,.88f,1,WHITE);
    }
    const char *prompt=translation("StartPrompt","Press X to start");
    unsigned pulse=RGBA(255,255,255,(int)(224+31*sinf(.16f*g->menuTicks)));
    if(language>0){
        localized(241,128,1,228,22,17,INK,prompt);
        localized(240,127,1,228,22,17,pulse,prompt);
    }else{
        classic_info(241,126,1,.82f,INK,prompt);
        classic_info(240,125,1,.82f,pulse,prompt);
    }
    if(choose_language_on_start(g)){
        char name[64];
        snprintf(name,sizeof name,"<  %s  >",translation("Language","English"));
        localized(241,160,1,160,16,13,INK,name);
        localized(240,159,1,160,16,13,WHITE,name);
    }
}
/* controllerConfig.xml puts the action labels around the controller. The
   diagram contains the leaders, while the game supplies all translated text. */
static void control_label(int x,int y,int width,const char *key,const char *english){
    if(language>0){
        const char *s=translation(key,english);
        localized(x+1,y+1,1,width,16,14,INK,s);
        localized(x,y,1,width,16,14,WHITE,s);
    }else{
        classic_info(x+1,y+1,1,.76f,INK,english);
        classic_info(x,y,1,.76f,WHITE,english);
    }
}
static void controller_screen(const Game *g,float fraction){
    classic_background();
    Frame panel=copy.languages?ART_GUIDE_BG:ART_POPUP;
    quad(panel.page,panel.x,panel.y,panel.w,panel.h,12,8,456,256,WHITE);
    classic_text(240,15,1,.72f,WHITE,"Game Controls");
    classic_strip(ART_HANDHELD,90,54);

    /* The 152 x 86 LCD uses the title reef and swimmers. Animate from the
       menu clock so opening this page from Pause leaves the stage untouched. */
    float t=(g->menuTicks+fraction)/HZ;
    Frame bg=ART_MAIN_BG;
    quad(bg.page,bg.x,bg.y,bg.w,bg.h,164,85,152,86,WHITE);
    draw_sprite(SPR_ANGEL,g->menuTicks/2,209+7*sinf(t*1.5f),127+5*sinf(t*2),.61f,1,WHITE);
    for(int j=0;j<3;j++)
        draw_sprite(SPR_MINNOW,g->menuTicks/2+4*j,268+(j%2)*17+3*sinf(t*1.6f+j),
                    113+13*j+3*sinf(2*t+j),.42f,-1,WHITE);

    control_label(119,41,118,"k4","Dash");
    control_label(337,41,172,"k3","Ability");
    control_label(55,132,70,"k1","Move fish");
    control_label(421,78,72,"Controls","Controls");
    control_label(421,113,72,"Back","Back");
    control_label(421,152,72,"k4","Dash");

    classic_info14(118,200,1,.62f,GOLD,"HOME");
    classic_info14(242,200,1,.62f,GOLD,"SELECT");
    classic_info14(343,200,1,.62f,GOLD,"START");
    control_label(118,211,112,"Quit","Exit");
    control_label(242,211,112,"Aquarium","Aquarium");
    control_label(343,211,96,"k5","Pause");
    classic_small_button(240,245,1,"Back");
}
static void aquarium_caption(const Game *g){
    if(g->menuTicks>=HZ*4)return;
    int alpha=g->menuTicks<3*HZ?255:(4*HZ-g->menuTicks)*255/HZ;
    unsigned color=RGBA(255,255,255,alpha);
    char buf[96];
    snprintf(buf,sizeof buf,"<  %d / 6    %s  >",g->page+1,copy.saverName[g->page]);
    Frame r=ART_MAP_BAR;
    quad(r.page,r.x,r.y,r.w,r.h,138,8,204,18,color);
    classic_info14(240,10,1,.68f,color,buf);
    quad(r.page,r.x,r.y,r.w,r.h,138,245,204,18,color);
    caption(240,248,1,200,14,11,color,"Browse","Left / Right - change scene      Circle - back");
}
static void credits_screen(const Game *g){
    classic_info_frame();
    heading(320,87,"The Team");
    if(g->creditPages<=1){
        paragraph(155,144,0,copy.credits[0]);paragraph(355,144,0,copy.credits[1]);
        classic_button(CX(313),CY(424.5f),1,"Done");
        return;
    }
    /* credits.xml and credits2..7.xml use 18 text blocks with occasional
       centered titles. Remove the leading blank lines used as XML spacers. */
    static const int columns[7][3]={{-1,1,2},{0,3,4},{-1,5,6},{9,7,8},{10,11,12},{13,14,15},{16,17,-1}};
    const int *row=columns[g->page];
    if(row[0]>=0)localized(240,75,1,250,21,11,GOLD,numbered("c",row[0],""));
    for(int col=0;col<2;col++){
        if(row[col+1]<0)continue;
        int wide=row[2]<0;
        float y=row[0]<0?78:97;
        const char *t=numbered("c",row[col+1],"");
        localized(wide?240:col?306:174,y,1,wide?230:126,202-y,10.5f,WHITE,t);
    }
    char buf[24];snprintf(buf,sizeof buf,"<  %d / 7  >",g->page+1);
    classic_info14(240,204,1,.57f,WHITE,buf);
    classic_button(240,235,1,g->page==6?"Done":"Continue");
}
/* Reflow in place using the original paragraph font's advances. Preserve
   intentional breaks, then fit the block above the shell buttons. */
static float fit_paragraph(char *text,int max_width,int height,float scale){
    int lines=1,width=0;
    char *space=NULL;
    for(char *p=text;*p;p++){
        if(*p==' ')space=p;
        const ClassicGlyph *ch=&ART_PARA_GLYPHS[classic_char(ART_PARA_GLYPHS,(unsigned char)*p)];
        width+=ch->w?ch->advance:5;
        if(*p!='\n' && width*scale>max_width && space){p=space;*p='\n';}
        if(*p=='\n'){lines++;width=0;space=NULL;}
    }
    scale=fminf(scale,height/(20.f*lines+2));
    for(char *p=text;p;){
        scale=fminf(scale,max_width/fmaxf(1,classic_width(ART_PARA_GLYPHS,p)));
        p=strchr(p,'\n');
        if(p)p++;
    }
    return scale;
}
static void expanded_lines(const char *src,int x,int y,int centered,int height,float scale){
    if(!*src)return;
    char text[512];
    snprintf(text,sizeof text,"%s",src);
    scale=fit_paragraph(text,244,height,scale);
    classic_info14(x,y,centered,scale,WHITE,text);
}
static void expanded_intro(const Game *g){
    const Stage *s=g->level;
    char title[96],body[512];
    snprintf(title,sizeof title,"Stage %d/%d: %s",g->stage,DC_STAGES,s->title);
    float size=fminf(.68f,249.f/classic_width(ART_INFO_GLYPHS,title));
    classic_info(240,42,1,size,WHITE,title);
    expanded_lines(s->tagline,240,62,1,21,.6f);
    int timedTickets=g->timed&&stage_mode(g)==DC_TICKETS;
    const char *advice=s->advice;
    if(timedTickets && (g->stage==75||g->stage==79))
        advice="You have one chance to eat as many fish as you can. Your Time Attack clock is on hold.";
    snprintf(body,sizeof body,"%s%s%s",s->intro,*s->intro&&*advice?"\n":"",advice);
    expanded_lines(body,118,86,0,103,.57f);
    if(!*body){
        /* The challenge files leave both paragraphs empty. Show their
           actual prey in growth order instead of a standard stage extra. */
        const signed char *order=prey_order(g);
        int count=0;
        while(count<4 && order[count]>=0 && order[count]<s->count)count++;
        float span=fminf(72,236.f/fmaxf(count,1));
        for(int i=0;i<count;i++)
            prey_portrait(g,order[i],240+(i-(count-1)*.5f)*span,132,span*CLASSIC_SCALE/36.f,255);
    }
    if(g->timed&&!s->bonus&&stage_mode(g)!=DC_SURVIVAL&&stage_mode(g)!=DC_TICKETS){
        char added[24],total[24];
        format_time(added,s->seconds*HZ);format_time(total,g->timeLeft);
        paragraph(330,343,2,"New Time Added:");paragraph(340,343,0,added);
        paragraph(330,365,2,"Total Time Attack Clock:");paragraph(340,365,0,total);
    }else if(timedTickets){
        expanded_lines("No life tickets in Time Attack. One fatal hit ends this round.",240,194,1,25,.57f);
    }else expanded_lines(s->objective[g->timed&&*s->objective[1]],240,194,1,25,.57f);
}
static void international_intro(const Game *g){
    int n=g->stage;
    const Stage *s=g->level;
    char buf[256];
    snprintf(buf,sizeof buf,"%s %d: %s",translation("Stage","Stage"),n,numbered("stage",n,s->title));
    localized(240,41,1,252,17,14,WHITE,buf);
    /* Flanking warning symbols and the two sharks belong with the tagline.
       Scaling the entire group into one corner made these nearly invisible. */
    int pair=n==6||n==12||n==21||n==23||n==27||n==40;
    int half=n==40?28:12;
    localized(240,62,1,pair?240-4*half:246,22,11,WHITE,numbered("tagline",n,s->tagline));
    int x0=480,y0=272,x1=0,y1=0,first=-1;
    for(unsigned i=0;i<sizeof ART_EXTRAS/sizeof *ART_EXTRAS;i++){
        if(ART_EXTRAS[i].stage!=n)continue;
        if(first<0)first=(int)i;
        int x=ART_EXTRAS[i].x,y=ART_EXTRAS[i].y;
        Frame r=ART_EXTRAS[i].art;
        if(pair && (int)i-first<2){
            float k=fminf(1,2.f*half/r.w);
            image(r,240+(x<240?-1:1)*(125-half),70,k,1,WHITE);
            continue;
        }
        if(n==17 && y>=160)continue;
        if(x<x0)x0=x;
        if(y<y0)y0=y;
        if(x+r.w>x1)x1=x+r.w;
        if(y+r.h>y1)y1=y+r.h;
    }
    if(x1>x0){
        float k=fminf(1,fminf(62.f/(x1-x0),81.f/(y1-y0)));
        for(unsigned i=first+(pair?2:0);i<sizeof ART_EXTRAS/sizeof *ART_EXTRAS;i++){
            if(ART_EXTRAS[i].stage!=n)break;
            Frame r=ART_EXTRAS[i].art;
            float x=341+(ART_EXTRAS[i].x+(r.w-x0-x1)*.5f)*k;
            float y=(n==17?119:136)+(ART_EXTRAS[i].y+(r.h-y0-y1)*.5f)*k;
            if(n==17 && ART_EXTRAS[i].y>=160){
                x=ART_EXTRAS[i].x<240?327:355;y=166;
            }
            image(r,x,y,k,1,RGBA(255,255,255,ART_EXTRAS[i].alpha));
        }
    }
    /* Share the available height across both paragraphs. Some translations
       put most of the instructions in the first, others in the second. */
    const char *intro=numbered("para1",n,s->intro),*advice=numbered("para2",n,s->advice);
    char body[1536];
    snprintf(body,sizeof body,"%s%s%s",intro,*intro&&*advice?"\n\n":"",advice);
    localized(112,87,0,x1?193:256,102,11,WHITE,body);
    if(g->timed&&!s->bonus){
        char a[24],b[24];
        format_time(a,s->seconds*HZ);format_time(b,g->timeLeft);
        snprintf(buf,sizeof buf,"%s %s\n%s %s",translation("New Time Added:","Time"),a,translation("Total Time Attack Clock:","Total"),b);
        localized(240,195,1,240,29,11,WHITE,buf);
    }else{
        const char *goal=numbered(g->timed?"timeObjectiveText":"objectiveText",n,s->objective[g->timed]);
        localized(240,196,1,225,24,11,WHITE,goal);
    }
}
