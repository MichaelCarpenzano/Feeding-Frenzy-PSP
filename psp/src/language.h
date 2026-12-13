#pragma once
/* One string table and one font page are resident. Only the optional Xbox
   package contains the eight localized tables. Offsets are in type.bin. */
typedef struct {uint16_t ch,u,v;uint8_t w;int8_t bearing;uint16_t advance;} Letter;
static struct {
    unsigned entries,letters;
    uint16_t key[512][2];
    Letter font[1200];
    char text[65536];
} lang;
_Static_assert(sizeof lang==79592,"Packed language schema");
static int language=-1;
static int load_language(const char *path,int id){
    if((unsigned)id>=copy.languages)return 0;
    FILE *fp=fopen(path,"rb");
    if(!fp)return 0;
    size_t offset=sizeof copy+id*(sizeof lang+sizeof pages[0]);
    int ok=!fseek(fp,offset,SEEK_SET)&&fread(&lang,sizeof lang,1,fp)==1 &&
        fread(pages[ART_PAGES],sizeof pages[0],1,fp)==1;
    fclose(fp);
    language=-1;
    if(!ok||!lang.entries||lang.entries>512||!lang.letters||lang.letters>1200)return 0;
    lang.text[sizeof lang.text-1]=0;
    for(unsigned i=0;i<lang.letters;i++){
        const Letter *l=&lang.font[i];
        if(l->u+l->w>512||l->v+14>512||!l->advance||l->advance>48)return 0;
    }
    for(unsigned i=1;i<lang.entries;i++)
        if(strcmp(lang.text+lang.key[i-1][0],lang.text+lang.key[i][0])>=0)return 0;
    language=id;
#if defined(__mips__)
    sceKernelDcacheWritebackAll();
#endif
    return 1;
}
static int load_presentation(const char *path){
    FILE *fp=fopen(path,"rb");
    if(!fp)return 0;
    int ok=fread(&copy,sizeof copy,1,fp)==1&&!memcmp(copy.magic,"FFT3",4)&&
        (copy.languages==0||copy.languages==LANGUAGE_COUNT)&&!fseek(fp,0,SEEK_END)&&
        ftell(fp)==(long)(sizeof copy+copy.languages*(sizeof lang+sizeof pages[0]));
    fclose(fp);
    language=-1;
    return ok&&(!copy.languages||load_language(path,0));
}
static int has_modern_art(void);
void presentation_start(Game *g){
    g->scene=SPLASH;g->menuTicks=0;
    g->languages=copy.languages?LANGUAGE_COUNT:1;
    if((unsigned)g->language>=(unsigned)g->languages)g->language=g->languageChosen=0;
    g->creditPages=copy.languages?7:1;
    g->hudAvailable=copy.languages && has_modern_art();
}
static const char *lookup(const char *key){
    if(language<0||!key||!*key)return NULL;
    int lo=0,hi=lang.entries;
    while(lo<hi){
        int mid=(lo+hi)/2;
        int diff=strcmp(key,lang.text+lang.key[mid][0]);
        if(diff>0)lo=mid+1;
        else if(diff<0)hi=mid;
        else return lang.text+lang.key[mid][1];
    }
    return NULL;
}
static const char *translation(const char *key,const char *fallback){
    const char *s=lookup(key);
    return s&&*s?s:fallback;
}
static const char *numbered(const char *key,int n,const char *fallback){
    char buf[48];snprintf(buf,sizeof buf,"%s%d",key,n);
    return translation(buf,fallback);
}
static const Letter *next_letter(const char **text){
    const unsigned char *p=(const unsigned char *)*text;
    unsigned code=*p++;
    if(code>=192){
        int extra=code>=224?2:1;
        code&=extra==2?15:31;
        while(extra-- && (*p&192)==128)code=code*64+(*p++&63);
    }
    *text=(const char *)p;
    int lo=0,hi=lang.letters;
    while(lo<hi){
        int mid=(lo+hi)/2;
        unsigned c=lang.font[mid].ch;
        if(c<code)lo=mid+1;
        else if(c>code)hi=mid;
        else return &lang.font[mid];
    }
    return NULL;
}
typedef struct {const char *begin,*end;int w;} TextLine;
/* Keep manual breaks. Prefer spaces for European words and allow breaks
   between CJK glyphs. Width is in unscaled font units. */
static int wrap_lines(const char *text,float width,TextLine lines[40],int *widest){
    int n=0;
    *widest=1;
    while(*text&&n<40){
        const char *start=text,*space=NULL;
        int w=0,before=0;
        while(*text&&*text!='\n'){
            const char *p=text;
            if(*text==' '){space=p;before=w;}
            const Letter *l=next_letter(&text);
            int add=l?l->advance:4;
            if(width>0 && w+add>width && p!=start){
                if(space&&space!=start&&(language<5||before*2>w)){text=space;w=before;}
                else text=p;
                break;
            }
            w+=add;
        }
        if(w>*widest)*widest=w;
        lines[n++]=(TextLine){start,text,w};
        if(*text=='\n')text++;
        while(*text==' ')text++;
    }
    return n;
}
static void localized(float x,float y,int align,float width,float height,float size,
                      unsigned color,const char *text){
    if(language<0||!text||!*text)return;
    TextLine lines[40];
    float scale=size/14.f;
    int single=height<1.65f*size, widest;
    int n=wrap_lines(text,single?0:width/scale,lines,&widest);
    /* A smaller font also fits more words per row. Rewrap to recover
       that room before shrinking all lines to fit the old row count. */
    if(!single && 14*n*scale>height){
        float lo=height/(14*n),hi=scale;
        for(int attempt=0;attempt<3;attempt++){
            float mid=(lo+hi)*.5f;
            int rows=wrap_lines(text,width/mid,lines,&widest);
            if(14*rows*mid<=height)lo=mid;
            else hi=mid;
        }
        scale=lo;n=wrap_lines(text,width/scale,lines,&widest);
    }
    scale=fminf(scale,fminf(width/widest,height/(14*n)));
    if(single)y+=(height-n*14*scale)*.5f;
    for(int i=0;i<n;i++){
        const char *s=lines[i].begin;
        float pen=x-lines[i].w*scale*(align==1?.5f:align==2?1.f:0.f);
        while(s<lines[i].end){
            const Letter *l=next_letter(&s);
            if(!l){pen+=4*scale;continue;}
            if(l->ch!=' ')quad(ART_PAGES,l->u,l->v,l->w,14,pen+l->bearing*scale,y,
                              l->w*scale,14*scale,color);
            pen+=l->advance*scale;
        }
        y+=14*scale;
    }
}
