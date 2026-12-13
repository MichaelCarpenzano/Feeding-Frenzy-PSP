/* FFDC v1/v2, mirrored in tools/dlc_pack.py. The pack never contains code.
   Check all offsets, stage data and textures before exposing the menu. */
#pragma once
static PackRecord scratch;

static int dc_record(int index,const PackRecord *r){
    const Stage *s=&r->level;
    if((unsigned)r->mode>DC_SURVIVAL || (unsigned)r->backdrop>=dc.backgrounds ||
       r->ability>DC_LURE || !r->player || r->player>dc.heroes || (r->mode==DC_TIMED_BONUS)!=s->bonus ||
       r->panel>dc.panels || (r->mode==DC_CHALLENGE)!=(r->panel!=0) ||
       !valid_stage(s,1))return 0;
    DlcStage *m=&stages[index];
    *m=(DlcStage){.mode=r->mode,.mapX=r->x,.mapY=r->y,.backdrop=r->backdrop,
                  .player=r->player,.ability=r->ability,.panel=r->panel,.prey={-1,-1,-1,-1}};
    /* Keep the smallest, newly accessible prey in each size tier. */
    int n=0;
    for(int t=0;t<3;t++){
        int pick=-1;
        for(int j=0;j<s->count;j++){
            const Group *a=&s->groups[j];
            if(r->skins[j]>dc.actors)return 0;
            m->skins[j]=r->skins[j];
            if(a->sprite>SPR_TUNA||a->kind>=POISON||a->kind==TAIL||
               a->food<=0||a->size>=s->size[t]||(t&&a->size<s->size[t-1]))continue;
            if(pick<0||a->size<s->groups[pick].size)pick=j;
        }
        if(pick>=0)m->prey[n++]=(signed char)pick;
    }
    recordCrc[index]=checksum(r,sizeof *r);
    return 1;
}
int dlc_load(const char *path){
    expanded=0;
    if(pack){fclose(pack);pack=NULL;}
    memset(cached,0,sizeof cached);
    FILE *fp=fopen(path,"rb");
    if(!fp)return 0;
    int ok=fread(&dc,sizeof dc,1,fp)==1 && !memcmp(dc.magic,"FFDC",4) &&
        dc.headerCrc==checksum(&dc,sizeof dc-4) && (dc.format==1||dc.format==2) &&
        dc.count==DC_STAGES && dc.stride==sizeof(PackRecord) && dc.variant<2 &&
        dc.backgrounds==15 && dc.actors>0 && dc.actors<=255 && dc.heroes>0 && dc.heroes<=32 &&
        !memcmp(dc.title,"Feeding Frenzy: Director's Cut",sizeof "Feeding Frenzy: Director's Cut") &&
        dc.panels==9 && dc.bytes==dc.count*dc.stride+dc.backgrounds*DC_BG_BYTES+
                  dc.actors*DC_NPC_BYTES+dc.heroes*DC_HERO_BYTES+
                  dc.panels*(dc.format==2?DC_MAP_BYTES:DC_PANEL_BYTES);
    uint32_t crc=UINT32_MAX;
    for(int i=0;ok&&i<DC_STAGES;i++){
        ok=fread(&scratch,sizeof scratch,1,fp)==1 && dc_record(i,&scratch);
        crc=crc_more(crc,&scratch,sizeof scratch);
    }
    if(ok){
        unsigned rest=dc.bytes-DC_STAGES*sizeof scratch;
        while(rest){
            size_t chunk=rest<sizeof scratch?rest:sizeof scratch;
            if(fread(&scratch,1,chunk,fp)!=chunk){ok=0;break;}
            crc=crc_more(crc,&scratch,chunk);
            rest-=chunk;
        }
    }
    if(!ok||~crc!=dc.crc||fgetc(fp)!=EOF||ferror(fp)){fclose(fp);return 0;}
    pack=fp;
    return 1;
}
int levels_select(int use_pack){
    if(use_pack && !pack)return 0;
    expanded=!!use_pack;
    return 1;
}
const DlcStage *stage_meta(int number){
    static const DlcStage empty={.prey={-1,-1,-1,-1}};
    if(!pack||number<1||number>DC_STAGES)return &empty;
    return &stages[number-1];
}
const Stage *stage_at(int number){
    if(!loaded||number<1||number>(expanded?DC_STAGES:STAGES))return NULL;
    int key=expanded?-number:number;
    for(int i=0;i<4;i++)if(cached[i]==key)return &cache[i];
    int i=slot++%4;
    if(expanded){
        long pos=sizeof dc+(number-1)*sizeof scratch;
        if(!pack||fseek(pack,pos,SEEK_SET)||fread(&scratch,sizeof scratch,1,pack)!=1||
           checksum(&scratch,sizeof scratch)!=recordCrc[number-1])return NULL;
        cache[i]=scratch.level;
    }else unpack_base(&cache[i],campaign[number-1]);
    cached[i]=key;
    return &cache[i];
}
/* Read one backdrop, shoal sheet or player sheet. Art IDs are one-based
   with zero reserved for native sprites, backdrop indices are zero-based. */
int dlc_art_read(int type,int id,void *out){
    if(!pack||!out)return 0;
    unsigned offset=sizeof dc+DC_STAGES*sizeof scratch,size;
    if(type==0 && (unsigned)id<dc.backgrounds)size=DC_BG_BYTES;
    else if(type==1 && id>0 && (unsigned)id<=dc.actors){
        offset+=dc.backgrounds*DC_BG_BYTES;
        --id;size=DC_NPC_BYTES;
    }else if(type==2 && id>0 && (unsigned)id<=dc.heroes){
        offset+=dc.backgrounds*DC_BG_BYTES+dc.actors*DC_NPC_BYTES;
        --id;size=DC_HERO_BYTES;
    }else return 0;
    return !fseek(pack,offset+size*id,SEEK_SET) && fread(out,1,size,pack)==size;
}
/* Reuse the two 512² gameplay textures for the duration of the briefing.
   The compact rows on disk include a neighboring texel at the join. */
int dlc_chart_read(int id,uint16_t *left,uint16_t *right){
    if(!pack || !left || !right || id<1 || (unsigned)id>dc.panels)return 0;
    unsigned size=dc.format==2?DC_MAP_BYTES:DC_PANEL_BYTES;
    long pos=sizeof dc+dc.bytes-(dc.panels-id+1)*size;
    if(fseek(pack,pos,SEEK_SET))return 0;
    if(dc.format==1)return fread(left+240*512,1,size,pack)==size;
    /* Temporarily store the caption after the compact left tile. Copy
       it across before expanding that tile into its final stride. */
    uint16_t *caption=left+386*480;
    if(fread(left,386*480*2,1,pack)!=1 || fread(right,258*480*2,1,pack)!=1 ||
       fread(caption,244*140*2,1,pack)!=1)return 0;
    for(int y=479;y>0;y--)memmove(right+y*512,right+y*258,258*2);
    for(int y=0;y<140;y++)memcpy(right+y*512+259,caption+y*244,244*2);
    for(int y=479;y>0;y--)memmove(left+y*512,left+y*386,386*2);
    return 2;
}
