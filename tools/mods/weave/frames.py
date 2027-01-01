"""Generate typed, synchronous V2 frames in addition to unmodified V1 site keys."""
import hashlib
import json
import re
from .weave import SCALAR, descendants, parents, text

NS="::pal4::mods::v2::"
NAME=re.compile(r"[A-Za-z_]\w*")
TYPES=("std::string","std::string_view")
def simple(t):
    return bool(SCALAR.fullmatch(t) or t in TYPES or
                re.fullmatch(r"std::(?:vector|array|optional)<(?:float|double|int|unsigned|std::u?int(?:8|16|32|64)_t|std::string)(?:,\s*\d+)?\s*>",t))


def qualified(src,node):
    scopes=[]
    for n in parents(node):
        if n.type in ("class_specifier","struct_specifier","namespace_definition"):
            name=n.child_by_field_name("name")
            scopes.append(text(src,name) if name else "(anonymous)")
    return "::".join(reversed(scopes))


def identity(item):
    f=item["frame"]
    # Handler binding ignores name-only changes, just like the v1 key.
    c=[item["contract"],f["phases"],[x["writable"] for x in f["parameters"]],bool(f["owner"])]
    if "borrowFrom" in f:c.append([f["result"],f["borrowFrom"]])
    if "resolvedResult" in f:c.append(f["resolvedResult"])
    if "returnPolicy" in f:c.append(["returnPolicy",f["returnPolicy"]])
    if "valueCodec" in f:c.append(["valueCodec",f["valueCodec"]])
    token=hashlib.sha256(json.dumps(c,sort_keys=True,separators=(",",":")).encode()).hexdigest()
    key="@engine/native::"+item["id"]+".frame(i32)->i32"
    f.update(target=key,fingerprint=hashlib.sha256(("pal4.native.v2:"+key+":"+token).encode()).hexdigest())
    return token


class Frames:
    def __init__(self,src,path,types,methods,records):
        self.src,self.path=src,path
        self.types,self.methods,self.records=types,methods,records
        self.local={}

    def classes(self,root):
        src=self.src
        # Include at TU scope even in a header containing only data members.
        start=3 if src.startswith(b"\xef\xbb\xbf") else 0
        yield start,b'#include "core/mods/frame.h"\n#line 1\n'
        for node in descendants(root):
            if node.type not in ("struct_specifier","class_specifier"):continue
            name=node.child_by_field_name("name")
            body=node.child_by_field_name("body")
            if not name or not body or body.has_error or not NAME.fullmatch(text(src,name)):continue
            if any(p.type in ("function_definition","template_declaration","lambda_expression","union_specifier") for p in parents(node)):continue
            leaf=text(src,name)
            owner=(qualified(src,node)+"::"+leaf).strip(":")
            fields,methods,code=[],[],[]
            trivial=node.type=="struct_specifier" and not any(c.type=="base_class_clause" for c in node.named_children)
            names=set()
            for m in body.named_children:
                if m.type=="comment":continue
                if m.type not in ("field_declaration","function_definition"):
                    trivial=False;continue
                t=m.child_by_field_name("type")
                if not t:trivial=False;continue
                ty=text(src,t)
                raw=text(src,m)
                static=any(c.type=="storage_class_specifier" and text(src,c)=="static" for c in m.named_children)
                for d in m.children_by_field_name("declarator"):
                    if d.type=="function_declarator":
                        n=d.child_by_field_name("declarator")
                        if not n:continue
                        fn=text(src,n)
                        if not NAME.fullmatch(fn):continue
                        label=owner+"::"+fn
                        self.methods.setdefault(label,set()).add(not static)
                        if static or m.type!="function_definition" or not m.child_by_field_name("body"):continue
                        if fn in names or not (ty=="void" or simple(ty)):continue
                        args=d.child_by_field_name("parameters")
                        if not args or "..." in text(src,args):continue
                        tail=src[args.end_byte:d.end_byte].decode()
                        if '&' in tail or 'volatile' in tail or 'consteval' in raw:continue
                        params=[]
                        for arg in args.named_children:
                            at=arg.child_by_field_name("type")
                            an=arg.child_by_field_name("declarator")
                            if not at or not simple(text(src,at)) or not an or an.type!="identifier":break
                            params.append(dict(name=text(src,an),type=text(src,at)))
                        else:
                            const="const" in tail
                            emit=f'if(v2v.method("{fn}",{len(params)},{str(const).lower()})){{'
                            for i,p in enumerate(params):
                                emit+=p["type"]+f' v2a{i}{{}};v2v.argument({i},{NS}bind(v2a{i}));'
                            call='this->'+fn+'('+','.join('v2a'+str(i) for i in range(len(params)))+')'
                            emit+=(call+';v2v.output({});' if ty=='void' else 'auto v2out='+call+';v2v.output('+NS+'bind(v2out));')+'return;}'
                            code.append(emit)
                            names.add(fn)
                            methods.append(dict(name=fn,parameters=params,result=ty,const=const))
                        continue
                    if not (simple(ty) or (hasattr(self,"extra_field") and self.extra_field(owner,ty))) or static or d.type!="field_identifier" or any(x.type=="bitfield_clause" for x in m.named_children):
                        trivial=False;continue
                    field=text(src,d)
                    writable=not any(x.type=="type_qualifier" and text(src,x) in ("const","volatile") for x in m.named_children)
                    trivial=trivial and writable and ty!="std::string_view"
                    fields.append(dict(name=field,type=ty,writable=writable))
                    code.append('v2v.field("'+field+'",'+NS+'bind(this->'+field+'));')
            if not code:continue
            if trivial and fields:
                self.records.add(owner)
                code.insert(0,'if(v2v.creating()){v2v.make<'+leaf+'>();return;}')
            meta=dict(fields=fields,methods=methods,factory=bool(trivial and fields),source=self.path)
            self.types.setdefault(owner,meta)
            yield body.end_byte-1,(' public: void pal4ReflectV2('+NS+'Visitor& v2v){'+''.join(code)+'} ').encode()

    def wrap(self,node,item,body):
        src=self.src
        raw=src[node.start_byte:body.start_byte].decode('utf8','replace')
        unsupported=("constexpr","consteval","noreturn","__declspec","__stdcall","...","volatile")
        if any(s in raw for s in unsupported) or any(a.type in ("template_declaration","function_definition","lambda_expression") for a in parents(node)):return "",""
        sig=item["signature"]
        if "operator" in sig or "#" in raw or "friend " in raw:return "",""
        target=sig.split("(")[0] if "(anonymous)" not in sig else sig.replace("(anonymous)","@anon").split("(")[0].replace("@anon","(anonymous)")
        owner,_,fn=target.rpartition("::")
        inline=node.parent.type=="field_declaration_list"
        has_self=(inline and not re.search(r"\bstatic\b",raw)) or self.methods.get(target)=={True}
        if not has_self:owner=""
        ret=item["return"]
        ident=item["id"]
        key="0x"+ident+"ULL"
        meta=dict(owner=owner,parameters=[],result=ret,replace=False)
        if ret=="constructor/destructor":
            if not owner and "::" not in text(src,node.child_by_field_name("declarator")):return "",""
            owner=target.rpartition("::")[0]
            if not owner or fn.lstrip("~")!=owner.rsplit("::",1)[-1]:return "",""
            phase="before" if fn.startswith("~") else "after"
            item["frame"]=dict(meta,owner=owner,phases=[phase],result="void")
            if phase=="before":return f'{NS}lifecycle({key},{NS}self(this));',""
            return f'{NS}Constructed v2ctor_{ident}{{{key},{NS}self(this)}};',""
        if not (item["replace"] or (simple(ret) and ret!="std::string_view") or
                ret in self.records or (qualified(src,node)+"::"+ret) in self.records):return "",""
        if not item["replace"] and (SCALAR.fullmatch(ret) or ret=="void" or b'#' in src[body.start_byte:body.end_byte]):return "",""
        if ret!="void" and not re.search(rb"\breturn\b",src[body.start_byte:body.end_byte]):return "",""
        params=[dict(p) for p in item["parameters"]]
        if any(not p["name"] and p["abi"]!="void" for p in params):
            decl=node.child_by_field_name("declarator")
            if not decl or decl.type!="function_declarator":return "",""
            plist=decl.child_by_field_name("parameters")
            entries=[p for p in plist.named_children if p.type!="comment"]
            if len(entries)!=len(params):return "",""
            for p,entry in zip(params,entries):
                if p["name"] or p["abi"]=="void":continue
                pd=entry.child_by_field_name("declarator")
                if not pd or pd.type not in ("pointer_declarator","reference_declarator"):return "",""
                names=[text(src,e) for e in descendants(pd) if e.type=="identifier"]
                if len(names)!=1:return "",""
                p["name"]=names[0]
        args=[]
        for p in params:
            if p["abi"]=="void":continue
            abi=p["abi"]
            if "volatile" in abi or p["name"] in ("this","__VA_ARGS__"):return "",""
            args.append(NS+'bind('+p["name"]+(',true' if '&' in abi else '')+')')
            meta["parameters"].append(dict(name=p["name"],type=abi,writable=bool(simple(p["type"]) and '*' not in abi and 'const' not in abi and p["type"]!='std::string_view')))
        # A lambda wraps the actual body, not a recursive re-call by name.
        closure="pal4_body_"+ident
        opening='auto '+closure+'=[&]() -> '+ret+' {'
        selfarg=NS+"self(this)" if owner else NS+"Slot{}"
        rest='};if('+NS+'enabled('+key+')){'
        if args:rest+=NS+'Slot pal4_args_'+ident+'[]={'+','.join(args)+'};'
        rest+=f'return {NS}invoke<{ret}>({key},{selfarg},'+("pal4_args_"+ident if args else "nullptr")+f',{len(args)},{closure});}}return {closure}();'
        item["frame"]=dict(meta,replace=True,phases=["before","around","replace","after"])
        return opening,rest
