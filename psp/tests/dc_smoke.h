/* QA EBOOT only. Exercise the real loader, renderer, menu and save paths.
   Short scenes deliberately skip the feeding grind. test_dc_game.c checks
   actual meal requirements against each converted stage separately. */
static void dc_smoke(Game *g,Pad *pad,int audio,int save_error){
    static int expected=1,timed=0,wait=0,steps=0,scenes=0,failed=0;
    static Scene previous=SPLASH;
    static unsigned start;
    *pad=(Pad){0};
    if(!steps){
        FILE *out=fopen("smoke.txt","w");
        if(out){
            fprintf(out,"FF 0.6.6 Director's Cut - automatic pack detection, shortened rounds\n");
            fprintf(out,"Restored HUD %s\n",modern_hud(g)?"Modern":"Classic");
            fclose(out);
        }
        start=sceKernelGetSystemTimeLow();
    }
    if(previous!=g->scene){previous=g->scene;wait=0;}
    int t=wait++;
    if(++steps>6800||!audio||save_error||!g->otherProfile||t>64)failed=1;
    switch(g->scene){
    case SPLASH:if(t==3)pad->press=ACCEPT;break;
    case TITLE:
        if(g->expanded){failed=1;break;}
        if(t<4)break;
        if(g->menu==7+timed)pad->press=ACCEPT;
        else if(g->menu==0||g->menu==1)pad->press=CHANGE;
        else if(g->menu==7||g->menu==8)pad->press=NEXT;
        else failed=1;
        break;
    case SELECT_STAGE:g->selected=1;pad->press=ACCEPT;break;
    case MAP:
        if(!g->expanded||g->timed!=timed||expected!=g->selected)failed=1;
        if(t==2)g->menuTicks=HZ-1;
        break;
    case INTRO:
        if(!g->level||g->stage!=expected||g->level!=stage_at(expected))failed=1;
        /* Visit End Game and return to Continue. On challenge maps
           the fish stays selected regardless of directional input. */
        if(stage_mode(g)==DC_CHALLENGE){
            /* Let the automatic pan settle with both axes held. */
            if(g->choice||g->mapTicks!=t)failed=1;
            pad->x=-1;pad->y=1;
            pad->press=t==26?ACCEPT:(t%2?PREV:NEXT);
            break;
        }
        if(g->choice!=(t==1))failed=1;
        if(t==0)pad->press=NEXT;
        else if(t==1)pad->press=PREV;
        else if(t==2)pad->press=ACCEPT;
        break;
    case PLAY:
        g->invuln=90;g->entering=0;
        if(!t){g->player.x=g->level->width*.5f;g->player.y=g->level->height*.5f;}
        if(t==2)pad->press=SPECIAL;
        pad->x=t<5?.65f:-.7f;
        if(t==9){
            g->scene=CLEARING;g->clearTimer=2;g->score+=250;g->foodCaught=2;
        }
        break;
    case CLEARING:break;
    case SAVER:pad->press=ACCEPT;break;
    case CLEARED:
        if(t==2){
            FILE *out=fopen("smoke.txt","a");
            if(out){
                fprintf(out,"%c %02d %-31s mode=%d groups=%d errors=%d\n",
                     timed?'T':'N',g->stage,g->level->title,stage_mode(g),(int)g->level->count,failed);
                fclose(out);
            }
            if(g->failed||expected!=g->stage)failed=1;
            scenes++;expected++;pad->press=ACCEPT;
        }
        break;
    case DONE:
        if(expected!=81)failed=1;
        if(!timed){timed=1;expected=1;pad->press=ACCEPT;}
        else if(t>=3){
            unsigned a[2],b[2];progress_read(a);dc_progress_read(b);
            if(scenes!=160||b[0]!=80||b[1]!=80||a[0]!=1||a[1]!=1)failed=1;
            FILE *out=fopen("smoke.txt","a");
            if(out){
                fprintf(out,"Levels %d, base unlocks %u/%u, expansion %u/%u, frames %u, elapsed %u us\n",
                        scenes,a[0],a[1],b[0],b[1],frames,sceKernelGetSystemTimeLow()-start);
                if(!failed)fprintf(out,"PASS\n");
                fclose(out);
            }
            quit=1;
        }
        break;
    case ENTRY:pad->press=BACK;break;
    case SCORES:pad->press=BACK;break;
    default:failed=1;break;
    }
    if(failed){
        FILE *out=fopen("smoke.txt","a");
        if(out){fprintf(out,"FAIL scene=%d stage=%d expected=%d step=%d audio=%d save=%d\n",
                  g->scene,g->stage,expected,steps,audio,save_error);fclose(out);}
        quit=1;
    }
}
