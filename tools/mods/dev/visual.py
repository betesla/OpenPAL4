"""One presentation, one receipt. All geometry uses the game's 800x600 canvas."""
from pathlib import Path
import hashlib
import math
import uuid

from PIL import Image, ImageDraw

from player import atomic, require

CONDITIONS = {"world":str,"name":str,"story":int,"script":str,"state":int,"ready":bool,
              "waiting":bool,"waitKind":str,"hud":bool,"map":bool,"flying":bool,
              "destination":int,"panels":bool,"camera":bool}


def validate(when, timeout):
    require(type(when) is dict and all(k in CONDITIONS and type(v) is CONDITIONS[k]
            for k,v in when.items()),"visual.condition","Expected typed scene predicates",fields=list(CONDITIONS))
    require(type(timeout) is int and 1<=timeout<=90000,"visual.timeout","Expected timeoutMs 1..90000")


def contains(box, x, y):
    left,top,w,h = box
    return left <= x < left+w and top <= y < top+h


def validate_options(options):
    # Reject invalid queries before a wait changes the simulator's position.
    if "x" in options or "y" in options:
        require(all(type(v) in (int,float) and math.isfinite(v) for v in (options.get("x"),options.get("y"))),
                "visual.point","Provide both numeric x and y in canvas units")
    w,h=options.get("width",98),options.get("height",44)
    require(type(w) is int and type(h) is int and 48<=w<=800 and 40<=h<=600,
            "visual.size","Expected a legal control size: 48..800 by 40..600")


def at_point(view,x,y):
    validate_options(dict(x=x,y=y))
    return dict(canvas=[x,y], toggle="toggle" in view and contains(view["toggle"]["rect"],x,y),
                controls=[{k:c[k] for k in ("owner","panel","id","hit")} for c in view["controls"]
                          if contains(c["rect"],x,y)],
                regions=[r for r in view["regions"] if contains(r["rect"],x,y)])


def suggest(view,w,h):
    """Top-left available placement, against both HUD and existing controls.

    In a free placement one may slide up to an obstacle bottom or y=0,
    then slide left until hitting a right edge. Do not sample a coarse grid.
    """
    validate_options(dict(width=w,height=h))
    if view["truncated"]:
        return None
    blocks=[item["rect"] for name in ("regions","controls") for item in view[name]]
    if "toggle" in view:
        blocks.append(view["toggle"]["rect"])
    blocks.sort()
    for y in sorted({0,*(math.ceil(b+d) for _,b,_,d in blocks if 0<b+d<=600-h)}):
        x=0
        for left,top,width,height in blocks:
            if x+w<=left:
                break
            if top<y+h and top+height>y and x<left+width:
                x=math.ceil(left+width)
        if x+w<=800:
            return [x,y,w,h]
    return None


def annotate(source,view,path):
    with Image.open(source) as img:
        rgb=img.convert("RGB")
    require(list(rgb.size)==view["image"],"visual.size","Framebuffer dimensions differ from the receipt")
    vx,vy=view["viewport"]
    require(vx>0 and vy>0,"visual.viewport","Missing UI viewport")
    ox,oy=view["origin"]
    s=view["scale"]
    def pixel(x,y):
        return round((ox+s*x)*rgb.width/vx),round((oy+s*y)*rgb.height/vy)
    draw=ImageDraw.Draw(rgb)
    def box(rect,color,weight):
        x,y,w,h=rect
        draw.rectangle([pixel(x,y),pixel(x+w,y+h)],outline=color,width=weight)
    for region in view["regions"]:
        box(region["rect"],"#55c8ff",1)
    if "toggle" in view:
        box(view["toggle"]["rect"],"#ddb150",1)
    for index,c in enumerate(view["controls"]):
        color="#ff5151" if c["overlap"] or not c["hit"] else "#42f595"
        box(c["rect"],color,2)
        draw.text(pixel(*c["center"]),str(index+1),fill=color,stroke_width=1,stroke_fill="black")
    rgb.save(path,compress_level=1)
    return dict(path=str(path),sha256=hashlib.sha256(path.read_bytes()).hexdigest())


def report(state,source,dest,options=None):
    options=options or {}
    view=state.get("visual")
    require(view and view["schema"]==1 and source.is_file(),"visual.missing","Missing live presentation")
    require(not view["truncated"],"visual.incomplete","HUD exceeded the observation budget")
    dest.mkdir(parents=True,exist_ok=False)
    marked=annotate(source,view,dest/"overlay.png")
    with Image.open(source) as img:
        img.convert("RGB").save(dest/"frame.png",compress_level=1)
    data={key:state[key] for key in ("scene","frame","sceneSerial","sceneFrame","steps","unavailable","visual")}
    data.update(image=str(dest/"frame.png"),overlay=marked,
                placement=suggest(view,options.get("width",98),options.get("height",44)))
    if "x" in options or "y" in options:
        data["point"]=at_point(view,options.get("x"),options.get("y"))
    atomic(dest/"receipt.json",data)
    return data


def observe(player,root,wait,options):
    validate_options(options)
    if wait:
        when=options.get("when",{})
        timeout=options.get("timeoutMs",30000)
        validate(when,timeout)
        state=player.send("wait",when=when,timeoutMs=timeout)
    else:
        state=player.send("visual")
    require(state.get("paused") and state["capture"]=="frame-%d.bmp"%state["frame"],
            "visual.stale","No matching private presentation")
    return report(state,player.root/state["capture"],Path(root)/"observations"/uuid.uuid4().hex,options)
