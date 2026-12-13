"""Compile the six reef layouts. Keep foreground props in front of the swimmers."""
from io import BytesIO
from types import SimpleNamespace
from xml.etree import ElementTree as ET
import struct

from PIL import Image
from catalog_saf import normalized

def resources(package):
    if not package:
        return {}
    from pack_art import xbox_images
    return {k:SimpleNamespace(data=v) for bundle, extent in (
        ("resources.xpr", (848,11984908)), ("resources2.xpr", (3775,9134092)))
        for k, v in xbox_images(package, bundle, extent, None).items()}

def layout(archive, xbox, name, layer):
    if name=="menu":
        prefix="config/stages/menustage" + ("_hdtv/" if xbox else "/")
    else:
        prefix=f"resources/backdrops/{name}/"
    suffix="_hdtv" if xbox and (name!="menu" or layer!="bg") else ""
    return ET.fromstring((xbox or archive)[prefix+layer+"layout"+suffix+".xml"].data)

def geometry(name, hd):
    # HDTV files specify positions on a 1280-wide canvas even when the
    # playfield is 800 units wide. The original props keep their aspect.
    if name=="menu":
        # Anchor the HDTV menu props to the seabed. At y=260 a 118-unit
        # coral must extend through the bottom of the 272-pixel viewport.
        return (480/1280, .75, 0) if hd else (.75,.75,-88)
    return (.375 if hd and name!="bigridge" else .6, .6, 0)

def background(archive, xbox, name):
    from pack_art import sprite, scaled
    if name=="menu":
        path="resources/backdrops/sunkentreasure/bgimg2.jpg" if xbox else "resources/menus/mainbg.jpg"
    else:
        path=f"resources/backdrops/{name}/bgimg{'2' if xbox else ''}.jpg"
    bg=Image.open(BytesIO((xbox or archive)[path].data)).convert("RGBA")
    if name!="menu" and bg.size!=((1280,960) if name=="bigridge" else (800,600)):
        raise ValueError(f"Unexpected dimensions for {name}")
    if name=="menu":
        bg=bg.resize((480,360),Image.Resampling.LANCZOS).crop((0,88,480,360))
    else:
        bg=scaled(bg)
    sx,sy,offset=geometry(name, bool(xbox))
    for item in layout(archive,xbox,name,"mg").iter("image"):
        path=normalized(item.get("file"))
        prop=sprite(xbox if path in xbox else archive,path)
        prop=scaled(prop, sy*float(item.get("scaleX",1)), sy*float(item.get("scaleY",1)))
        bg.alpha_composite(prop,(round(sx*int(item.get("x",0))),round(sy*int(item.get("y",0)))+offset))
    return bg

def plants(archive):
    from pack_art import SCENES
    return sorted({normalized(n.get("file")) for name in (*SCENES,"menu")
                   for n in layout(archive,{},name,"fg").iter("image")})

def reef_data(archive,xbox):
    from pack_art import SCENES
    paths=plants(archive)
    data=bytearray()
    for name in (*SCENES,"menu"):
        sx,sy,offset=geometry(name,bool(xbox))
        props=[]
        for layer in ("bg","mg","fg"):
            for node in layout(archive,xbox,name,layer).iter():
                is_stream=node.tag=="particleSystem" and "bubblestream" in node.get("file","").lower()
                if not is_stream and not (layer=="fg" and node.tag=="image"):
                    continue
                path=normalized(node.get("file"))
                idx=-1 if is_stream else paths.index(path)+1
                props.append(struct.pack("<iffff",idx,float(node.get("x",0))*sx,float(node.get("y",0))*sy+offset,
                                         sy/.6*float(node.get("scaleX",1)),sy/.6*float(node.get("scaleY",1))))
        if len(props)>12:
            raise ValueError("Too many reef props")
        data+=b"".join(props).ljust(12*20,b"\0")
    return data

def opening(xbox):
    if not xbox:
        return Image.new("RGBA",(480,272))
    with Image.open(BytesIO(xbox["resources/splash/hd_gamesplash.jpg"].data)) as source:
        if source.size!=(1280,720):
            raise ValueError("Unexpected splash dimensions")
        return source.convert("RGBA").resize((480,272),Image.Resampling.LANCZOS)
