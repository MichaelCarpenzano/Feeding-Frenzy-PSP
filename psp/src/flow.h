#pragma once
/* Only the initial map is a stage selector. Keep the run alive between stages. */
static int cycle(int index,int count,unsigned key){
    if(key&(PREV|UP))return (index+count-1)%count;
    if(key&(NEXT|CHANGE))return (index+1)%count;
    return index;
}
/* Game Over places Continue on the right. Briefings and results place it
   on the left. Stop at the ends of either row and allow vertical cycling. */
static int row_button(int action,int left,unsigned key){
    if(key&PREV)return left;
    if(key&NEXT)return !left;
    return cycle(action,2,key);
}
/* Two display samples can contribute button edges to one update. Never
   move focus and confirm an unseen selection with the same input. */
static unsigned menu_action(Scene scene,unsigned key){
    if(scene==MAP)return 0;
    if(key&BACK)return BACK;
    if((key&START)&&(scene==PAUSE||scene==AQUARIUM))return START;
    if((key&GUIDE)&&(scene==TITLE||scene==PAUSE||scene==INTRO||scene==CONTROLS))
        return GUIDE;
    if((key&VIEW)&&(scene==TITLE||scene==SCORES||scene==SAVER||scene==AQUARIUM))
        return VIEW;
    unsigned h=key&(PREV|NEXT),v=key&(UP|CHANGE);
    if((h||v)&&scene!=CONTROLS&&scene!=DONE&&scene!=SAVER){
        if(h==(PREV|NEXT))h=0;
        if(v==(UP|CHANGE))v=0;
        /* A diagonal on Options moves rows without toggling a checkbox. */
        if(v&&(scene==OPTIONS||scene==PAUSE))return v;
        return h?h:v;
    }
    return key&(START|ACCEPT);
}
/* The base and add-on have independent campaigns. Only settings and the
   base game's achievement ledger remain shared in the front end. */
static int choose_campaign(Game *g,int expanded){
    if(g->expanded==expanded)return 1;
    if(expanded&&(!g->directorsCutInstalled||!g->otherProfile))return 0;
    if(!levels_select(expanded))return 0;
    Profile *p=g->profile;g->profile=g->otherProfile;g->otherProfile=p;
    for(int i=0;i<2;i++){
        unsigned n=g->unlocked[i];
        g->unlocked[i]=g->otherUnlocked[i];g->otherUnlocked[i]=n;
    }
    g->foodBank=g->profile?g->profile->foodBank:0;
    g->expanded=expanded;
    g->selected=g->unlocked[0];
    g->level=stage_at(1);g->stage=1;
    return g->level!=NULL;
}
static int title_move(int menu,unsigned key){
    static const unsigned char up[]={4,6,7,8,2,2,3,0,1};
    static const unsigned char down[]={7,8,4,6,0,0,1,2,3};
    static const unsigned char left[]={1,0,3,2,6,4,5,8,7};
    static const unsigned char right[]={1,0,3,2,5,6,4,8,7};
    if((unsigned)menu>=9)return 0;
    if(key&PREV)return left[menu];
    if(key&NEXT)return right[menu];
    if(key&UP)return up[menu];
    return key&CHANGE?down[menu]:menu;
}
static void home(Game *g){
    g->menu=g->timed+(g->expanded?7:0);
    choose_campaign(g,0);
    g->scene=TITLE;g->menuTicks=g->mapFrom=g->choice=0;
}
static void end_run(Game *g){
    if(g->profile&&profile_rank(g->profile,g->timed,g->score)<PROFILE_ROWS){
        g->scene=ENTRY;g->scorePage=g->timed;g->cursor=0;g->menu=g->timed+(g->expanded?7:0);
        strcpy(g->playerName,g->profile->defaultName);
        if(!g->playerName[0])strcpy(g->playerName,"A");
    }else home(g);
}
static void show_map(Game *g,int from,int selected){
    if(g->scene!=SELECT_STAGE)g->mapTicks=0;
    g->mapFrom=from;g->selected=selected;g->scene=MAP;
    g->menuTicks=g->choice=0;
}
static void brief(Game *g){
    if(g->expanded&&!stage_at(g->selected)){
        home(g);g->directorsCutInstalled=g->menu=0;return;
    }
    begin_stage(g,g->selected,g->mapFrom!=0);
    g->scene=INTRO;sound(g,SND_INTRO);
}
static void menu_input(Game *g,unsigned key){
    int notice=award_notice(g);
    /* A challenge map has one active fish. A direction must never focus
       an invisible End Game button or swallow Cross on the same tick. */
    int challenge=g->scene==INTRO && stage_mode(g)==DC_CHALLENGE;
    if(challenge)key&=~(PREV|NEXT|UP|CHANGE);
    if(g->scene==SPLASH && !choose_language_on_start(g))key&=ACCEPT|START;
    key=notice>=0?key&(ACCEPT|START|BACK):menu_action(g->scene,key);
    int confirm=key&(ACCEPT|START);
    if(key&(PREV|NEXT|UP|CHANGE))sound(g,SND_HOVER);
    if(key&(ACCEPT|START|BACK|GUIDE|VIEW))sound(g,SND_CLICK);
    if(notice>=0){
        if(confirm||(key&BACK))g->newAwards&=~(1u<<notice);
        return;
    }
    g->menuTicks++;
    if(key==GUIDE&&g->scene!=CONTROLS){
        g->returnScene=g->scene;g->scene=CONTROLS;g->menuTicks=0;
        return;
    }
    if(key==VIEW&&g->scene!=AQUARIUM){
        g->returnScene=g->scene;g->page=g->scene==SAVER?g->saver:0;
        g->scene=AQUARIUM;g->menuTicks=0;return;
    }
    switch(g->scene){
    case SPLASH:
        if(choose_language_on_start(g))g->language=cycle(g->language,g->languages,key);
        if(confirm){
            g->languageChosen=g->languages>1;
            g->scene=TITLE;g->menuTicks=0;
        }
        break;
    case CONTROLS:
        if(confirm||(key&(BACK|GUIDE))){g->scene=g->returnScene;g->menuTicks=0;}
        break;
    case AQUARIUM:{
        int page=cycle(g->page,aquarium_count(g->foodBank),key);
        if(page!=g->page||key&ACCEPT)g->menuTicks=0;
        g->page=page;
        if(key&(BACK|START|VIEW)){g->scene=g->returnScene;g->menuTicks=0;}
        break;
    }
    case TITLE:
        ++g->ticks;
        if(key&(PREV|NEXT|UP|CHANGE))g->menuTicks=0;
        g->menu=g->directorsCutInstalled?title_move(g->menu,key):cycle(g->menu,7,key);
        if(g->menu<2)g->timed=g->menu;
        if(g->menu>=7)g->timed=g->menu-7;
        if(confirm){
            switch(g->menu){
            case 0:case 1:case 7:case 8:
                if(!choose_campaign(g,g->menu>=7)){
                    choose_campaign(g,0);g->directorsCutInstalled=g->menu=0;break;
                }
                if(!g->timed&&g->unlocked[0]>1){
                    g->selected=g->unlocked[0];g->scene=SELECT_STAGE;g->menuTicks=g->mapTicks=0;
                }else show_map(g,0,1);
                break;
            case 2:g->scene=OPTIONS;g->option=OPT_SOUND;break;
            case 3:g->scene=SCORES;break;
            case 4:g->returnScene=TITLE;g->scene=CONTROLS;g->menuTicks=0;break;
            case 5:g->scene=ACHIEVEMENTS;g->awardPage=0;break;
            case 6:g->scene=CREDITS;g->page=g->menuTicks=0;break;
            }
        }
        break;
    case ENTRY:{
        static const char letters[]=" ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
        char *name=g->playerName;
        if(confirm){
            profile_insert(g->profile,g->timed,g->score,name);
            g->scene=SCORES;break;
        }
        if(key&BACK){home(g);break;}
        if((key&PREV)&&g->cursor)g->cursor--;
        if((key&NEXT)&&g->cursor<PROFILE_NAME-2){
            g->cursor++;
            if(!name[g->cursor]){name[g->cursor]='A';name[g->cursor+1]=0;}
        }
        if(key&(UP|CHANGE)){
            const char *p=strchr(letters,name[g->cursor]);
            int index=p?(int)(p-letters):0;
            name[g->cursor]=letters[cycle(index,sizeof letters-1,key)];
        }
        break;
    }
    case SCORES:
        if(g->directorsCutInstalled){
            int page=cycle(2*g->expanded+g->scorePage,4,key);
            if(choose_campaign(g,page/2))g->scorePage=page%2;
        }else g->scorePage=cycle(g->scorePage,2,key);
        if(confirm||(key&BACK)){choose_campaign(g,0);g->scene=TITLE;}
        break;
    case ACHIEVEMENTS:
        g->awardPage=cycle(g->awardPage,ACH_COUNT,key);
        if(confirm||(key&BACK))g->scene=TITLE;
        break;
    case CREDITS:
        if((key&BACK)||(confirm&&g->page+1>=g->creditPages))g->scene=TITLE;
        else if(confirm)g->page++;
        else if(g->creditPages>1)g->page=cycle(g->page,g->creditPages,key);
        break;
    case OPTIONS:
        if((key&BACK)||(confirm&&g->option==OPT_DONE)){
            g->scene=TITLE;break;
        }
        if(key&(UP|CHANGE)){
            do{
                g->option=cycle(g->option,OPT_COUNT,key);
            }while((g->option==OPT_HUD && !g->hudAvailable) ||
                   (g->option==OPT_LANGUAGE && g->languages<=1));
        }
        if(confirm||(key&(NEXT|PREV))){
            if(g->option==OPT_SOUND)g->muteEffects^=1;
            if(g->option==OPT_MUSIC)g->muteMusic^=1;
            if(g->option==OPT_HELP)g->hideHelp^=1;
            if(g->option==OPT_HUD)g->modernHud^=1;
            if(g->option==OPT_LANGUAGE && g->languages>1)
                g->language=cycle(g->language,g->languages,confirm?NEXT:key);
        }
        break;
    case SELECT_STAGE:
        ++g->mapTicks;
        if(key&BACK){home(g);break;}
        g->selected=cycle(g->selected-1,g->unlocked[0],key)+1;
        if(confirm)show_map(g,0,g->selected);
        break;
    case MAP:
        ++g->mapTicks;
        /* Original loading map advances automatically. */
        if(g->menuTicks>=HZ)brief(g);
        break;
    case LOST:
        if(g->timed||!g->continues){
            if(confirm||(key&BACK))end_run(g);
        }else{
            g->choice=row_button(g->choice,1,key);
            if((key&BACK)||(confirm&&g->choice==1))end_run(g);
            else if(confirm){
                --g->continues;g->lives=3;g->scene=PLAY;g->failed=0;
                respawn(g);entrance_start(g,0);sound(g,SND_SPAWN);
            }
        }
        break;
    case PAUSE:
        if(key&(START|BACK)){g->scene=g->pausedFrom;break;}
        g->choice=cycle(g->choice,2,key);
        if(key&ACCEPT){
            if(g->choice==1){
                /* Ending during the outgoing school, Mermaid or result cue
                   must not discard an already earned unlock. */
                if(g->pausedFrom!=PLAY&&!g->failed)credit_stage(g);
                g->continues=0;g->failed=1;g->scene=LOST;g->choice=0;sound(g,SND_GAMEOVER);
            }
            else g->scene=g->pausedFrom;
        }
        break;
    case SAVER:
        if(confirm||(key&BACK)){g->scene=CLEARED;g->menuTicks=0;}
        break;
    case DONE:
        if(confirm||(key&BACK))end_run(g);
        break;
    case INTRO:case CLEARED:
        /* begin_stage resets the map clock. Controls and award prompts
           suspend the pan without restarting it when dismissed. */
        if(challenge && g->mapTicks<HZ)++g->mapTicks;
        g->choice=challenge?0:row_button(g->choice,0,key);
        if((key&BACK)||(confirm&&g->choice==1)){
            if(g->scene==CLEARED&&g->stage<stage_count(g))g->selected=g->stage+1;
            end_run(g);
        }else if(confirm){
            if(g->scene==INTRO){g->scene=PLAY;entrance_start(g,1);sound(g,SND_SPAWN);}
            else if(g->stage==stage_count(g)){g->scene=DONE;g->menuTicks=0;}
            else show_map(g,g->stage,g->stage+1);
        }
        break;
    default:break;
    }
}
