#include "levels.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

/* pack_levels.py serializes little-endian 32-bit integers and IEEE floats.
   PSP and the host test machine both read these directly. */
_Static_assert(sizeof(Group) == 384 && offsetof(Group, fixed) == 100, "Group layout");
_Static_assert(sizeof(Stage) == 23920 && offsetof(Stage, groups) == 140, "Stage layout");
/* Keep FFL2 in its original packed layout. Expand only the current stage
   and its neighbours, so 80 large records never occupy PSP RAM together. */
static unsigned char campaign[STAGES][4300];
static int loaded,expanded;
static Stage cache[4];
static int cached[4];
static unsigned slot;
static FILE *pack;
static DlcStage stages[DC_STAGES];
typedef struct {
    char magic[4];
    uint32_t format,count,stride,variant,backgrounds,actors,bytes,crc;
    char title[64];
    uint32_t heroes,panels,reserved[4],headerCrc;
} PackHeader;
typedef struct {
    int32_t mode,x,y,backdrop;
    Stage level;
    unsigned char skins[60],player,ability,panel,padding;
} PackRecord;
_Static_assert(sizeof(PackHeader)==128 && sizeof(PackRecord)==24000,"FFDC layout");
static PackHeader dc;
static uint32_t recordCrc[DC_STAGES];

static uint32_t crc_more(uint32_t crc,const void *data, size_t length) {
    const unsigned char *bytes = data;
    static uint32_t table[256];
    if(!table[1])for(unsigned j=0;j<256;j++){
        uint32_t v=j;
        for(int i=0;i<8;i++)v=(v>>1)^((v&1u)?0xedb88320u:0u);
        table[j]=v;
    }
    while(length--)crc=table[(crc^*bytes++)&255]^(crc>>8);
    return crc;
}
static uint32_t checksum(const void *data,size_t length){
    return ~crc_more(UINT32_MAX,data,length);
}

static int valid_stage(const Stage *s,int dlc) {
    if (!memchr(s->title, 0, sizeof s->title) || !memchr(s->name, 0, sizeof s->name))
        return 0;
    if(dlc){
        if(s->width<640||s->width>1600||s->height<480||s->height>960||
           s->seconds>6000||s->goal>100000000||s->bonus<0||s->bonus>1||
           s->finale<0||s->finale>1||s->sprite>SPR_TUNA)return 0;
    }else if (!((s->width == 800 && s->height == 600) || (s->width == 1280 && s->height == 960)))
        return 0;
    if (s->count < 1 || s->count > (dlc?GROUPS:15) || s->goal < 1 || s->seconds < !dlc ||
        s->track < 1 || s->track > 4 || (unsigned)s->background >= BG_COUNT ||
        (unsigned)s->sprite >= SPR_COUNT || s->finishFrame < 1 || s->finishFrame > 6 ||
        !(s->halfWidth > 0 && s->halfHeight > 0))
        return 0;
    for (int i = 0; i < 3; i++) {
        if (s->threshold[i] <= 0 || !(s->scale[i] > 0) || !(s->size[i] > 0))
            return 0;
    }
    if (!memchr(s->tagline, 0, sizeof s->tagline) || !memchr(s->intro, 0, sizeof s->intro) ||
        !memchr(s->advice, 0, sizeof s->advice) ||
        !memchr(s->objective[0], 0, sizeof s->objective[0]) ||
        !memchr(s->objective[1], 0, sizeof s->objective[1]) ||
        (unsigned)s->illustration >= SPR_COUNT || !(s->accel > 0) || !(s->speed > 0) ||
        !(s->mermaidMin > 0 && s->mermaidMin <= s->mermaidMax && s->starAccel > 0))
        return 0;
    int limited = 0;
    for (int i = 0; i < s->count; i++) {
        const Group *g = &s->groups[i];
        if ((unsigned)g->sprite >= SPR_COUNT || (unsigned)g->kind > POWERUP ||
            (unsigned)g->edge > TOP || g->pool < 1 || g->pool > (dlc?1000:60))
            return 0;
        if(dlc && (!(g->scale>0 && g->scale<=1000) || (unsigned)g->school>1000 ||
           g->food< -100000 || g->food>100000 || !(g->rx>0&&g->ry>0)))return 0;
        if (g->limited) limited += g->pool;
        for (int t = 0; t < 3; t++) {
            if (g->cap[t] < 0 || g->delayMin[t] < 0 || g->delayMax[t] < g->delayMin[t])
                return 0;
        }
    }
    return s->bonus ? limited == s->goal : s->threshold[2] == s->goal;
}
static void unpack_base(Stage *s,const unsigned char *raw){
    memset(s,0,sizeof *s);
    memcpy(s,raw,140);
    raw+=140;
    for(int i=0;i<15;i++,raw+=228){
        memcpy(&s->groups[i],raw,172);
        memcpy(&s->groups[i].hot,raw+172,56);
    }
    memcpy(s->hot,raw,740);
}

int levels_load(const char *path) {
    loaded = expanded = 0;
    memset(cached,0,sizeof cached);
    FILE *fp = fopen(path, "rb");
    if (!fp) return 0;
    uint32_t header[4];
    int ok = fread(header, sizeof header, 1, fp) == 1 &&
             memcmp(header, "FFL2", 4) == 0 && header[1] == STAGES &&
             header[2] == sizeof campaign[0] &&
             fread(campaign, sizeof campaign, 1, fp) == 1 &&
             fgetc(fp) == EOF && !ferror(fp);
    fclose(fp);
    if (!ok || checksum(campaign, sizeof campaign) != header[3]) return 0;
    for (int i = 0; i < STAGES; i++){
        unpack_base(cache,campaign[i]);
        if (!valid_stage(cache,0))return 0;
    }
    loaded = 1;
    return 1;
}

#include "dc_levels.h"
