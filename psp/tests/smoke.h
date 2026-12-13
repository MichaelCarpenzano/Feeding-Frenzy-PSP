/* Separate QA executable. Cycle every stage and music transition in PPSSPP.
   Shorten each round to a few seconds, then force the last bite or timer. */
static unsigned frames;
static void smoke_present(void){frames++;}
#include "dc_smoke.h"
static void smoke_input(Game *g,Pad *pad,int audio,const unsigned best[2],int save_error){
    if(g->directorsCutInstalled){dc_smoke(g,pad,audio,save_error);return;}
    static unsigned start;
    static int step,expected=1,fail,finished,paused,resumed,moved,dashed,special;
    static int maps,intros,mermaids,stars,pearls,hold;
    static int credits,selector,dialogs,toggles,gallery,earned,opening,guide,reefs,locales,modern;
    *pad=(Pad){0};
    if(!step){
        start=sceKernelGetSystemTimeLow();
        Profile *p=g->profile;
        int languages=g->languages,creditPages=g->creditPages;
        modern=g->hudAvailable;
        game_init(g,1234);g->profile=p;
        g->languages=languages?languages:1;g->creditPages=creditPages?creditPages:1;
        g->hudAvailable=modern;
        g->scene=SPLASH;
        g->unlocked[0]=STAGES;
        profile_defaults(p);
        FILE *fp=fopen("smoke.txt","w");
        if(fp){fprintf(fp,"FF 0.6.6 - scripted navigation, final contacts / bonus timeouts\n");fclose(fp);}
    }
    step++;
    if(!audio||save_error)fail++;
    if(step==2)opening=g->scene==SPLASH;
    if(step>=5&&step<=40&&step%5==0){
        if(g->scene==SPLASH) locales|=1<<g->language;
        pad->press=NEXT;
    }
    if(step==45)pad->press=GUIDE;
    if(step==55 && g->scene!=SPLASH)fail++;
    if(step==65)pad->press=ACCEPT;
    if(step==70){g->foodBank=10000;pad->press=VIEW;}
    if(step>=78&&step<=118&&(step-78)%8==0){
        if(g->scene==AQUARIUM)reefs|=1<<g->page;
        pad->press=NEXT;
    }
    if(step==126)pad->press=BACK;
    if(step==130){g->foodBank=0;if(g->scene!=TITLE||g->language)fail++;}
    if(step==135)pad->press=GUIDE;
    if(step==145){
        guide=g->scene==CONTROLS && g->returnScene==TITLE;
        if(!guide)fail++;
        pad->press=GUIDE;
    }
    if(step==150&&(g->scene!=TITLE||g->menu!=0))fail++;
    if(award_notice(g)>=0){
        earned++;
        pad->press=ACCEPT;
        return;
    }
    /* Visit both game descriptions, toggle each category twice, then leave
       through Done. Everything below uses the ordinary menu input route. */
    if(step==180||step==330||step==535||step==540||step==580)pad->press=NEXT;
    if(step==345||step==520||step==545||step==585)pad->press=ACCEPT;
    if(step==380||step==420||step==460||step==400||step==440||step==480)pad->press=ACCEPT;
    if(step==390&&g->scene==OPTIONS&&g->muteEffects)toggles++;
    if(step==430&&g->scene==OPTIONS&&g->muteMusic)toggles++;
    if(step==470&&g->scene==OPTIONS&&g->hideHelp)toggles++;
    if(step==410||step==450||step==490)pad->press=CHANGE;
    if(modern){
        if(step==491 && (g->option!=OPT_HUD || modern_hud(g)))fail++;
        if(step==493)pad->press=NEXT;
        if(step==496 && !modern_hud(g))fail++;
        if(step==498)pad->press=PREV;
        if(step==500 && modern_hud(g))fail++;
        if(step==502)pad->press=ACCEPT;
        if(step==507)pad->press=CHANGE;
    }
    if(g->languages>1){
        if(step==508 && g->option!=OPT_LANGUAGE)fail++;
        if(step==509)pad->press=CHANGE;
    }
    if(step==510&&(g->option!=OPT_DONE||g->muteEffects||g->muteMusic||g->hideHelp))fail++;
    if(step==530&&(g->scene!=TITLE||g->menu!=2))fail++;
    if(step==530 && modern && hud_style_read()!=1)fail++;
    if(step>530 && modern_hud(g)!=modern)fail++;
    /* Open Controls from its own title link, then move right to Achievements. */
    if(step==550){
        if(g->scene!=CONTROLS||g->returnScene!=TITLE)fail++;
        pad->press=BACK;
    }
    if(step==551){
        if(g->scene!=TITLE||g->menu!=4)fail++;
        pad->press=NEXT;
    }
    if(step==552)pad->press=ACCEPT;
    if(step==553)pad->press=PREV;
    if(step==555){gallery=g->scene==ACHIEVEMENTS&&g->awardPage==ACH_COUNT-1;pad->press=BACK;}
    if(step==560)pad->press=NEXT;
    if(step==565)pad->press=ACCEPT;
    if(step>=566&&step<=572){
        if(g->scene==CREDITS)credits|=1<<g->page;
        pad->press=step==572?BACK:NEXT;
    }
    if(g->scene==SELECT_STAGE){
        int t=g->menuTicks;
        if(t>=60&&t<=120&&t%5==0)pad->press=PREV;
        if(t==150)selector=g->selected==27;
        if(t>=218&&t<=244&&t%2==0)pad->press=NEXT;
        if(t==320){
            if(g->selected!=1)fail++;
            g->unlocked[0]=1;pad->press=ACCEPT;
        }
    }
    if(g->scene==MAP){
        if(!g->menuTicks)maps++;
        if(g->selected>4)g->menuTicks=HZ-1;
    }
    if(g->scene==INTRO){
        if(!g->menuTicks)intros++;
        if(g->stage!=1&&g->menuTicks>=(g->stage==4||g->stage==17?100:3))pad->press=ACCEPT;
    }
    if(g->stage==1&&(g->scene==INTRO||g->scene==CLEARED)){
        int t=g->menuTicks;
        if(t==24||t==88)pad->press=PREV;
        if(t==40||t==70)pad->press=NEXT;
        if(t==32&&g->choice!=0)fail++;
        if((t==60||t==80)&&g->choice!=1)fail++;
        if(t<110)return;
        if(g->choice!=0)fail++;
        dialogs++;
        pad->press=ACCEPT;
    }
    if(g->scene==PAUSE){
        paused=1;
        if(++hold==45)pad->press=UP;
        if(hold>=90){
            if(g->choice!=1)fail++;
            pad->press=START; /* Must resume even with End Game highlighted. */
        }
    }
    if(g->scene==MERMAID){
        if(!g->mermaidTime)mermaids++;
        if(g->stage==1){
            for(int i=0;i<MAX_STARS;i++)if(g->drop[i].facing)stars=1;
        }else if(g->mermaidTime>2){
            g->mermaidActive=0;memset(g->drop,0,sizeof g->drop);
        }
    }
    if(g->scene==CLEARING&&g->stage!=1)g->clearTimer=1;
    if(g->scene==PLAY){
        if(g->stage!=expected)fail++;
        int t=g->ticks;
        if(g->stage==1){
            if(t==34)pad->press=DASH;
            if(t==35)dashed=g->dash>0;
            if(t==42&&!paused)pad->press=START;
            if(t==43)resumed=paused;
        }
        if(t<60)pad->x=.92f;
        if(t>=50&&t<75)pad->y=.8f;
        if(g->stage>=9&&t==36)pad->press=SPECIAL;
        if(g->stage==9&&t==37)special=g->special>0;
        if(g->stage==33&&t==55)moved=g->camX>240;
        int stop=(g->stage%8==1||g->stage==35||g->stage==40)?95:30;
        if(g->stage==10||g->stage==11||g->stage==18)stop=120;
        if(g->stage==4){
            stop=160;
            *pad=(Pad){0};
            if(t==0){
                g->entering=0;
                g->player=(Body){.x=500,.oldx=500,.y=543,.oldy=543,.facing=1};
                g->invuln=200;
                for(int i=0;i<MAX_FISH;i++){
                    Fish *f=&g->fish[i];
                    if(f->active&&g->level->groups[f->group].kind==OYSTER&&f->wave==0){
                        f->shellPhase=OPEN;f->timer=80;f->pearl=BLACK_PEARL;
                    }
                }
            }
            if(t>=40&&t<48)pad->x=.4f;
            if(g->pearls)pearls=1;
        }
        if(t==stop){
            if(g->level->bonus)g->timeLeft=1;
            else{
                *pad=(Pad){0};
                g->player=(Body){.x=400,.y=300,.oldx=400,.oldy=300,.facing=1};
                g->deaths=g->entering=0;
                g->pending=g->biteWait=g->confused=g->stun=0;g->tier=2;g->grow=g->dying=0;g->invuln=15;
                memset(g->fish,0,sizeof g->fish);
                g->food=g->level->goal-1;
                for(int i=0;i<g->level->count;i++){
                    const Group *a=&g->level->groups[i];
                    if(g->stage==40?a->kind!=BOSS:(a->kind>PUFFER||a->kind==TAIL||a->size>g->level->size[2]))continue;
                    g->fish[0]=(Fish){.group=i,.active=1,.pos=g->player};
                    g->fish[0].pos.x+=(g->level->halfWidth-.5f*(g->level->hot[0]+g->level->hot[2]))*g->level->scale[2]
                        -a->bodyX*a->scale;
                    g->fish[0].pos.y+=.5f*(g->level->hot[1]+g->level->hot[3])*g->level->scale[2]
                        -a->bodyY*a->scale;
                    break;
                }
            }
        }
        if(t>stop+12){fail++;finished=1;}
    }
    if(g->scene==SAVER)pad->press=ACCEPT;
    if(g->scene==CLEARED&&g->stage==STAGES){pad->press=ACCEPT;return;}
    if(g->scene==CLEARED||g->scene==DONE){
        if(!finished){
            if(g->stage!=expected || (g->scene==DONE)!=(expected==40))fail++;
            FILE *fp=fopen("smoke.txt","a");
            if(fp){
                fprintf(fp,"%02d %-27s frames=%u score=%d best=%u errors=%d\n",
                        g->stage,g->level->title,frames,g->score,best[0],fail);
                fclose(fp);
            }
            expected++;
            if(g->scene==DONE)finished=1;
            else pad->press=ACCEPT;
        }else finished++;
    }
    if(step>6300||finished>70||(finished&&fail)){
        unsigned scores[2],unlocks[2];
        records_read(scores);progress_read(unlocks);
        if(!opening||!guide||reefs!=63||locales!=(1<<g->languages)-1||credits!=(1<<g->creditPages)-1)fail++;
        if(step>6300||expected!=41||toggles!=3||!credits||!gallery||earned<5||!selector||dialogs!=2||!paused||!resumed||!moved||!dashed||!special||maps!=40||intros!=40||!mermaids||!stars||!pearls||
           scores[0]!=best[0]||!scores[0]||unlocks[0]!=40)fail++;
        FILE *fp=fopen("smoke.txt","a");
        if(fp){
            fprintf(fp,"splash %d languages %02x controls %d aquariums %02x credits %02x\n",opening,locales,guide,reefs,credits);
            fprintf(fp,"title toggles %d selector 40-27-1 %d stage dialogs %d\n",toggles,selector,dialogs);
            fprintf(fp,"HUD %s\n",modern?"Modern":"Classic");
            fprintf(fp,"achievements gallery %d notices %d\n",gallery,earned);
            fprintf(fp,"pause %d resume %d dash %d camera %d suction %d audio %d unlock %u\n",
                    paused,resumed,dashed,moved,special,audio,unlocks[0]);
            fprintf(fp,"maps %d intros %d mermaids %d star drops %d stage 4 pearl %d\n",
                    maps,intros,mermaids,stars,pearls);
            fprintf(fp,"%s after %u frames, %u us\n",fail?"FAIL":"PASS",frames,sceKernelGetSystemTimeLow()-start);
            fclose(fp);
        }
        quit=1;
    }
}
