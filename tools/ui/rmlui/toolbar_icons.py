"""Compile shared clean toolbar layers and cached UI effects into RML sprites.

Only Pillow is required. No review server, original atlas modification, native
renderer branch or per-frame blur is involved. Geometry stays in RML percentages
of the source sprite, preserving the original control's sizing and hit rectangle.
"""
import hashlib
import json
import math
import re
import xml.etree.ElementTree as ET
from pathlib import Path
from PIL import Image,ImageChops,ImageFilter


def palette(image,low,high,minimum=0):
    lo=bytes.fromhex(low.lstrip('#'));hi=bytes.fromhex(high.lstrip('#'))
    result=image.copy();pixels=[]
    data=image.tobytes()
    for i in range(0,len(data),4):
        r,g,b,a=data[i:i+4]
        t=minimum+(1-minimum)*(.2126*r+.7152*g+.0722*b)/255
        pixels.append((*[round(lo[k]+(hi[k]-lo[k])*t) for k in range(3)],a))
    result.putdata(pixels);return result


def outline_alpha(alpha,width):
    """Same round dilation and fractional edge coverage as the review page."""
    result=Image.new('L',alpha.size)
    radius=math.ceil(width)
    for dy in range(-radius,radius+1):
        for dx in range(-radius,radius+1):
            distance=math.hypot(dx,dy)
            if distance>width+.5:continue
            weight=min(1,width+.5-distance)
            shifted=Image.new('L',alpha.size);shifted.paste(alpha,(dx,dy))
            if weight<1:shifted=shifted.point([round(a*weight) for a in range(256)])
            result=ImageChops.lighter(result,shifted)
    return result


def colored(alpha,color,opacity=1):
    result=Image.new('RGBA',alpha.size,color)
    result.putalpha(alpha.point([round(a*opacity) for a in range(256)]));return result


def glow(alpha,settings,*,body=True):
    """Review strength=100%: two broad passes, plus the body's tight pass."""
    radius=settings['radius'];amount=min(1,settings['gain']*.5)
    broad=colored(alpha.filter(ImageFilter.GaussianBlur(radius*4)),settings['color'],amount)
    result=Image.alpha_composite(broad,broad)
    if body:
        tight=colored(alpha.filter(ImageFilter.GaussianBlur(radius*1.6)),settings['color'],amount)
        result=Image.alpha_composite(result,tight)
    return result


class ToolbarIcons:
    def __init__(self,source,output):
        self.source=Path(source);self.output=Path(output);self.members={};self.cache={};self.images={}
        self.definition=json.loads((self.source/'toolbar.json').read_text(encoding='utf-8'))
        if self.definition['format']!=1 or self.definition['glow_strength']!=1:
            raise ValueError('Unsupported toolbar recipe/strength')

    def matches(self,reference):
        match=re.fullmatch(r'set:zuoxia0 image:([a-z]+)([1-4])',reference)
        return match if match and match[1] in self.definition['families'] else None

    def load(self,name):
        if name not in self.cache:
            if name not in self.definition['files'] or Path(name).name!=name:
                raise ValueError('Unknown toolbar master')
            path=self.source/name
            if hashlib.sha256(path.read_bytes()).hexdigest()!=self.definition['files'][name]:
                raise ValueError('Toolbar master hash mismatch: '+name)
            with Image.open(path) as im:self.cache[name]=im.convert('RGBA')
        return self.cache[name]

    def save(self,name,image):
        uri='../toolbar/'+name+'.tga'
        self.images.setdefault(uri,image)
        return uri

    def markup(self,reference):
        match=self.matches(reference)
        if not match:return None
        family=match[1];f=self.definition['families'][family];width,height=f['size'];pad=self.definition['padding']
        sources=[]
        for state,name in zip('1234',('normal','hover','pressed','disabled')):
            member=f'toolbar/{family}-frame-{state}.tga';path=self.output/member
            if member not in self.members:
                frame=self.compose(family,state,f,f['states'][state])
                path.parent.mkdir(parents=True,exist_ok=True);frame.save(path)
                self.members[member]={'file':member,'sha256':hashlib.sha256(path.read_bytes()).hexdigest()}
            sources.append(f'src-{name}="../{member}"')
        style=f'left:{-pad/width*100:.9g}%;top:{-pad/height*100:.9g}%;width:{(width+2*pad)/width*100:.9g}%;height:{(height+2*pad)/height*100:.9g}%;'
        return '<pal4-state-image '+' '.join(sources)+f' duration="0.15" style="{style}" />'

    def compose(self,family,state,f,s):
        """Cache a frame from independent masters, never from a review screenshot."""
        width,height=f['size'];pad=self.definition['padding']
        result=Image.new('RGBA',(width+2*pad,height+2*pad))
        layers=ET.fromstring('<layers>'+self.layers(family,state,f,s)+'</layers>')
        for layer in layers:
            style=dict(pair.split(':',1) for pair in layer.get('style').strip(';').split(';'))
            x=float(style['left'].strip('%'))*width/100;y=float(style['top'].strip('%'))*height/100
            w=float(style['width'].strip('%'))*width/100;h=float(style['height'].strip('%'))*height/100
            image=self.images[layer.get('src')].resize((round(w),round(h)),Image.Resampling.BICUBIC)
            opacity=float(style['opacity'])
            if opacity!=1:image.putalpha(image.getchannel('A').point([round(a*opacity) for a in range(256)]))
            result.alpha_composite(image,(round(x+pad),round(y+pad)))
        return result

    def layers(self,family,state,f,s):
        width,height=f['size'];pad=self.definition['padding'];full=(width+2*pad,height+2*pad)
        parts=[]
        def image(uri,rect,opacity=1,role='body'):
            x,y,w,h=rect
            style=f'left:{x/width*100:.9g}%;top:{y/height*100:.9g}%;width:{w/width*100:.9g}%;height:{h/height*100:.9g}%;opacity:{opacity:.9g};'
            parts.append(f'<img class="toolbar-layer toolbar-{role}" src="{uri}" style="{style}" />')
        def full_layer(name,im,role):
            image(self.save(name,im),(-pad,-pad,*full),role=role)
        base=self.load(s['background'])
        base_name=Path(s['background']).stem
        if s.get('background_palette'):
            p=s['background_palette'];base=palette(base,p['low'],p['high']);base_name+='-gold'
        bx,by,bw,bh=s.get('background_rect',f['background_rect'])
        if s.get('background_glow'):
            padded=Image.new('RGBA',(base.width+2*pad,base.height+2*pad));padded.alpha_composite(base,(pad,pad))
            g=glow(padded.getchannel('A'),s['background_glow'],body=False)
            image(self.save(base_name+'-glow',g),(bx-pad*bw/base.width,by-pad*bh/base.height,
                  g.width*bw/base.width,g.height*bh/base.height),role='base-glow')
        image(self.save(base_name,base),(bx,by,bw,bh),role='background')
        if s.get('shadow'):
            shadow=s['shadow'];im=self.load(shadow['file']);x,y=shadow['offset']
            image(self.save(Path(shadow['file']).stem,im),(x*4,y*4,*im.size),shadow['opacity'],'shadow')
        body=self.load(s['body']);sx,sy=s.get('body_scale',[1,1]);ox,oy=[v*4 for v in s.get('body_offset',[0,0])]
        # Effect masks include the final pose transform, so the white outline
        # remains a constant logical width even after a non-uniform art fit.
        placed=Image.new('RGBA',full)
        transformed=body.resize((round(body.width*sx),round(body.height*sy)),Image.Resampling.BICUBIC)
        placed.alpha_composite(transformed,(round(pad+ox),round(pad+oy)))
        outline=None;emitter=placed
        if s.get('outline'):
            o=s['outline'];outline=colored(outline_alpha(placed.getchannel('A'),o['width']*4),o['color'])
            emitter=Image.alpha_composite(emitter,outline)
        if s.get('emission'):
            smoke=self.load(s['emission']);mask=Image.new('RGBA',full)
            smoke=smoke.resize((round(smoke.width*sx),round(smoke.height*sy)),Image.Resampling.BICUBIC)
            mask.alpha_composite(smoke,(round(pad+ox),round(pad+oy)))
            mask.putalpha(mask.getchannel('A').point([round(a*s.get('emission_opacity',.38)*s.get('emission_glow_gain',.2)) for a in range(256)]))
            emitter=Image.alpha_composite(emitter,mask)
        if s.get('glow'):full_layer(family+'-'+state+'-glow',glow(emitter.getchannel('A'),s['glow']),'glow')
        if outline is not None:full_layer(family+'-'+state+'-outline',outline,'outline')
        body_name=Path(s['body']).stem
        if s.get('desaturate'):
            body=palette(body,s['tint'],s['disabled_style']['highlight'],.15);body_name+='-disabled'
        image(self.save(body_name,body),(ox,oy,body.width*sx,body.height*sy))
        if s.get('emission'):
            smoke=self.load(s['emission'])
            image(self.save(Path(s['emission']).stem,smoke),(ox,oy,smoke.width*sx,smoke.height*sy),s.get('emission_opacity',.38),'smoke')
        return ''.join(parts)
