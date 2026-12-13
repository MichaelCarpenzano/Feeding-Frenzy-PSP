"""Subset the XBLA language files and font sheets into separately loadable PSP pages."""
import re
import struct
import numpy as np
from io import BytesIO
from xml.etree import ElementTree as ET
from PIL import Image
from catalog_saf import normalized

LANGUAGES = ("en","fr","de","it","sp","jp","kr","ch")
# Compact PSP labels for graphic-only Xbox buttons and handheld-specific actions.
SHORT = {
    "Language": "English|Français|Deutsch|Italiano|Español|日本語|한국어|ZH (TW)",
    "New Game": "New Game|Nouvelle partie|Neues Spiel|Nuova partita|Nueva partida|ゲーム開始|새 게임|新遊戲",
    # Use the same mode names as lboard16 without its "Mode" prefix or suffix.
    "Time Attack": "Time Attack|Contre la montre|Zeitangriff|Sfida a tempo|Contrarreloj|タイム アタック|타임 어택|計時模式",
    "High Scores": "High Scores|Meilleurs scores|Bestenliste|Punteggi|Récords|ハイスコア|최고 점수|最高分數",
    "Aquarium": "Aquarium|Aquarium|Aquarium|Acquario|Acuario|アクアリウム|수족관|海底世界",
    "The Team": "The Team|Équipe|Team|Squadra|Equipo|スタッフ|제작진|製作人員",
    "Unlocked": "Unlocked|Débloqué|Freigeschaltet|Sbloccato|Desbloqueado|解除|달성|已解除",
    "Name": "Name|Nom|Name|Nome|Nombre|名前|이름|玩家",
    "New high score!": "New high score!|Nouveau record !|Neuer Rekord!|Nuovo record!|¡Nuevo récord!|ハイスコア!|최고 점수!|最高分數!",
}
# Match the PSP face button and direction keys to the language of the XBLA
# action. SELECT is printed on the device in every region.
PAD_NAMES = {
    "en":("Triangle","D-pad"), "fr":("Triangle","Touches directionnelles"),
    "de":("Dreieck","Steuerkreuz"), "it":("Triangolo","Tasti direzionali"),
    "sp":("Triángulo","Cruceta"), "jp":("三角ボタン","方向キー"),
    "kr":("삼각형","방향키"), "ch":("三角鍵","方向鍵"),
}
KEYS = {
    "StartPrompt":"startscreen_pressa", "Credits":"config_helpandoptions_haocredits",
    "Achievements":"config_pauseScreen_NONAME5", "Game Options":"config_optionScreen_optionsTitle",
    "Options":"config_helpandoptions_haooptions","Sound":"config_optionScreen_NONAME1",
    "Music":"config_optionScreen_NONAME2","Help Bubbles":"config_optionScreen_NONAME3",
    "Game Paused":"config_pauseScreen_optionsTitle","End Game":"config_pauseScreen_NONAME6",
    "Resume":"config_pauseScreen_NONAME1","Continue":"credits_continue",
    "Back":"config_controllerConfig_NONAME","Done":"config_gameWon_continueBtnText",
    "Quit Game":"config_confirmScreen_confirmButtonText","Quit":"config_confirmScreen_confirmButtonText",
    "Controls":"config_helpandoptions_haocontrols","Game Controls":"config_controllerConfig_configTitle","Normal Mode":"lboard15",
    "Win":"config_gameWon_congrat","WinTimed":"config_gameWon_timedMode",
    "GAME OVER":"config_gameOver_loadingText","CONGRATULATIONS!!!":"config_gameWon_title",
    "Food Bank Total:":"config_Stages_stageCompleteBase_upperFoodBankHeader",
    "Loading...":"config_mapLayout_loadingText","Back to Menu":"config_stageChooser_backBtnText",
    "Choose a stage":"gamemaplayout_choose",
    "Next up:":"gamemaplayout_nextup","No Time Bonus":"stageendscreen_nobonus",
    "Congratulations!":"config_achievements_title", "Earned":"config_achievements_ach_text",
    "New Time Added:":"config_timeObjectiveLine1Header","Total Time Attack Clock:":"config_timeObjectiveLine2Header",
    "Stage":"stagemgr_stage","Continues":"stagemgr_continues","Objective":"config_Stages_SmallFishSmallPond_startScreen_objectiveText",
    "Timed":"config_Stages_SmallFishSmallPond_startScreen_timeObjectiveText",
}
for key, suffix in zip(("STAGE COMPLETE!","Food Bank:","Time Attack Clock:","Fish Eaten:","Pearls Eaten:",
                         "Percent Complete:","Time Bonus!","Time Remaining:","Time Bonus:","Score:","Fun Fact"),
                        ("congrats","upperFoodBankHeader","upperTimeModeTimeLeftHeader","bonusRatioHeader",
                         "bonusRatioHeader2","bonusPercentHeader","TimeBonusHeader","TimeBonusTimeLeftHeader",
                         "TimeBonusBonusHeader","TimeBonusFinalScoreHeader","FunFactTitle"),strict=True):
    KEYS[key]="config_Stages_stageCompleteBase_"+suffix

def phrases(xbox,code):
    root=ET.fromstring(xbox["localisation/strings_"+code+".xml"].data)
    source={s.get("_locID"):s.get("string","").replace("\\n","\n").strip() for s in root.iter("string")}
    out={k:source[v] for k,v in KEYS.items()}
    out.update({k:v.split("|")[LANGUAGES.index(code)] for k,v in SHORT.items()})
    out["StartPrompt"]=re.sub(r"\bA\b","X",out["StartPrompt"])
    triangle,directions=PAD_NAMES[code]
    out["Guide"]=triangle+" - "+out["Controls"]
    out["View"]="SELECT - "+out["Aquarium"]
    out["Browse"]="<   >        O - "+out["Back"]
    out["Edit"]=directions+" - "+out["Name"]+"      X - "+out["Done"]
    out["Goal"]=out["Food Bank:"]+" 10,000   /   6"
    for fmt,src,lo,hi in (("c","config_credits_col",0,18),("k","config_controllerConfig_Text",1,6),
                          ("rank","rank_",1,22),("fact","config_toolTips_funFacts_NONAME",1,52),
                          ("a","ach_",1,13),("d","ach_d",1,13),("tip","config_mainMenu_NONAME",1,3)):
        for i in range(lo,hi):
            out[fmt+str(i)]=source[src+str(i)]
    # The PSP's left callout has 70 pixels. Keep the XBLA verb and drop
    # the redundant "fish" in the two languages that exceed this width.
    if code in ("fr","de"):
        out["k1"]={"fr":"Déplacer","de":"Bewegen"}[code]
    stages=ET.fromstring(xbox["config/stages/stagemanifest.xml"].data).findall("stage")
    for i,stage in enumerate(stages,1):
        out[f"stage{i}"]=source[stage.get("name")]
        path="config/stages/"+normalized(stage.get("path"))+"/startscreen.xml"
        # Some archived start screens have duplicate presentation attributes.
        for tag in re.findall(rb"<textSub\b[^>]*>", xbox[path].data):
            fields=dict(re.findall(r'(\w+)\s*=\s*"([^"]*)"',tag.decode()))
            name=fields.get("name")
            if name not in ("tagline","para1","para2","objectiveText","timeObjectiveText"):
                continue
            value=source.get(fields.get("string"),"")
            if not value:
                continue
            if (i,name) in ((4,"para2"),(5,"para2"),(13,"para2"),(15,"para2")):
                value=re.sub(r"\bA\b","X",value)
            elif (i,name) in ((9,"para2"),(11,"para2"),(17,"para1")):
                value=re.sub(r"\b[AX]\b","R",value)
            out[name+str(i)]=value
    # Xbox strings sometimes use typographical punctuation absent on their sheet.
    return {k:v.translate(str.maketrans({"’":"'","‘":"'","“":'"',"”":'"',"–":"-","—":"-","\xa0":" ","\ufeff":""}))
            for k,v in out.items()}

def glyphs(xbox,code):
    lang=code if code in ("jp","kr","ch") else "figs"
    result={}
    for font in ("menus/infotext14","hud/textfont"):
        path="resources/"+font+"_"+lang
        xml=xbox[path+".xml"].data
        sheet=Image.open(BytesIO(xbox[path+".png"].data)).convert("RGBA")
        root=ET.fromstring(xml)
        gap=int(root.get("gap"))
        height=int(root.get("height"))+gap
        for row,data in enumerate(re.split(rb"<!--\s*row \d+\s*-->",xml)[1:]):
            u=0
            for m in re.findall(rb"<glyph\b[^>]+/>",data):
                node=ET.fromstring(m)
                ch,a,b,c=(int(node.get(k)) for k in ("char","a","b","c"))
                width=b+gap
                if u+width>sheet.width or (row+1)*height>sheet.height:
                    raise ValueError(f"Invalid font row in {path}")
                if chr(ch) not in result:
                    result[chr(ch)]=(sheet,(u,row*height,u+width,(row+1)*height),a-gap//2,a+b+c)
                u+=width
    return result

def hud_graphics(page,xbox,code):
    """The final 152 rows of each font page hold the HDTV overlay.
    Locations are shared with src/modern_hud.h. No extra pages on the PSP.
    """
    def texture(name,size):
        path="resources/hud/"+name+".png"
        with Image.open(BytesIO(xbox[path].data)) as source:
            if source.size!=size:
                raise ValueError("Unexpected Xbox HUD layout in "+path)
            return source.convert("RGBA")

    suffix="" if code=="en" else "_"+code
    # Filter the tiny legends once, leaving guard pixels between panels.
    for name,extent,pos,packed in (
        ("hudbg1"+suffix,(346,84),(2,360),(194,47)),
        ("hudbg2"+suffix,(271,84),(200,360),(152,47)),
        ("hudbg3",(97,35),(356,360),(54,20)),
        ("growmetermarkerflipy",(16,13),(416,360),(9,7))):
        page.paste(texture(name,extent).resize(packed,Image.Resampling.LANCZOS),pos)

    # Keep the original Segoe TV glyph metrics and the seven SF Fedora
    # letters used by the three layers of the Frenzy indicator.
    digits=texture("digifont_figs",(512,64))
    page.paste(digits.crop((0,0,512,40)),(0,410))
    frenzy=texture("frenzyfontwhite_figs",(512,512))
    u=1
    for x,y,w in ((364,50,31),(246,100,32),(333,50,31),(125,100,33),
                  (0,150,34),(462,100,28),(3,0,16)):
        page.paste(frenzy.crop((x,y,x+w,y+50)),(u,455))
        u+=w+2

def language_data(xbox,code):
    from pack_art import pack4444
    letters=glyphs(xbox,code)
    # The Japanese subset lacks the kanji for the language and Triangle.
    if code=="jp":
        chinese=glyphs(xbox,"ch")
        for ch in "語三角":
            letters.setdefault(ch,chinese[ch])
    messages=phrases(xbox,code)
    chars=set("".join(messages.values())+"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 +-:<>/(),!?%.'")-{"\n"}
    missing=chars-letters.keys()
    if missing:
        raise ValueError(f"Unmapped glyphs in {code}: {ascii(''.join(sorted(missing)))}")
    if len(chars)>1200 or len(messages)>512:
        raise ValueError(f"Language table overflow: {code}")
    # One 512-square GE texture at a time, regardless of installed language count.
    page=Image.new("RGBA",(512,512))
    lookup=bytearray()
    x=y=0
    for ch in sorted(chars):
        image,box,bearing,advance=letters[ch]
        scale=14/(box[3]-box[1])
        width=max(1,round((box[2]-box[0])*scale))
        if x+width>512:
            x=0
            y+=14
        if y+14>358:
            raise ValueError(f"Font page full for {code}")
        page.paste(image.crop(box).resize((width,14),Image.Resampling.LANCZOS),(x,y))
        lookup+=struct.pack("<HHHBbH",ord(ch),x,y,width,round(bearing*scale),max(1,round(advance*scale)))
        x+=width
    hud_graphics(page,xbox,code)
    text=bytearray()
    index=bytearray()
    for k,v in sorted(messages.items()):
        offset=len(text)
        text+=k.encode()+b"\0"
        index+=struct.pack("<HH",offset,len(text))
        text+=v.encode()+b"\0"
    if len(text)>65535:
        raise ValueError("Language string bank full")
    return (struct.pack("<II",len(messages),len(chars))+index.ljust(512*4,b"\0")
            +lookup.ljust(1200*10,b"\0")+text.ljust(65536,b"\0")+pack4444(np.asarray(page)))
