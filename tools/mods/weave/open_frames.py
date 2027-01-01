"""P2 additions. Never relax an existing V1/V2 contract to gain a new channel."""
import re
from .frames import Frames, NS, qualified, simple
from .weave import parents, descendants, text

def compact(s):
    return re.sub(r"\s*([<>,:*&])\s*",r"\1",s.strip())

def split_args(s):
    start=depth=0
    for i,c in enumerate(s):
        if c=="<":depth+=1
        if c==">":depth-=1
        if not depth and c==",":
            yield s[start:i]
            start=i+1
    yield s[start:]


class Types:
    """Lexical lookup only; no guesses based on a globally matching short name."""
    def __init__(self):
        self.aliases={}
        self.enums=set()
        self.values=set()
        self.frozen=set()

    def index(self,src,root):
        for n in descendants(root):
            if n.type not in ("alias_declaration","enum_specifier"):continue
            if any(p.type in ("function_definition","template_declaration","lambda_expression") for p in parents(n)):continue
            name=n.child_by_field_name("name")
            if not name:continue
            owner=(qualified(src,n)+"::"+text(src,name)).strip(":")
            if n.type=="enum_specifier":
                # Scoped, fixed underlying storage; non-fixed enums are not arbitrary integers.
                if re.match(r"enum\s+(?:class|struct)\b",text(src,n)):self.enums.add(owner)
            else:
                t=n.child_by_field_name("type")
                if t:self.aliases.setdefault(owner,set()).add(compact(text(src,t)))

    def resolve(self,t,scope,depth=0):
        if depth>7:return None
        t=compact(t)
        if simple(t) and t!="std::string_view":return t
        if t in ("std::monostate","std::uintptr_t","std::intptr_t"):return t if t=="std::monostate" else None
        container=re.fullmatch(r"std::(array|optional|vector|pair|variant)<(.+)>",t)
        if container:
            kind,inner=container.groups()
            parts=list(split_args(inner))
            if kind=="array":
                if len(parts)!=2 or not parts[-1].isdigit():return None
                parts.pop()
            if kind=="vector" and parts==["bool"]:return None
            if all(self.resolve(part,scope,depth+1) for part in parts):return t
            return None
        parts=scope.split("::") if scope else []
        for i in range(len(parts),-1,-1):
            name="::".join(parts[:i]+[t])
            if name in self.values or name in self.enums:return name
            if name in self.aliases:
                choices=self.aliases[name]
                if len(choices)!=1:return None
                return self.resolve(next(iter(choices)),name.rpartition("::")[0],depth+1)
        return None


class OpenFrames(Frames):
    def __init__(self,*args,db):
        super().__init__(*args)
        self.db=db
    def classes(self,root):
        self.db.index(self.src,root)
        yield from super().classes(root)
        self.db.values.update(self.records)
    def extra_field(self,owner,ty):
        # An old by-value record may not acquire new mandatory members. P1's
        # factory records contain no unsupported fields, by construction.
        if owner in self.db.frozen:return False
        key=self.db.resolve(ty,owner)
        return bool(key and key.startswith("std::variant<"))

    def wrap(self,node,item,body):
        src=self.src
        sig=item["signature"]
        raw=src[node.start_byte:body.start_byte].decode("utf8","replace")
        ret=item["return"]
        is_life=ret=="constructor/destructor"
        decl=node.child_by_field_name("declarator")
        # Recovery nodes may start at the callback name instead of its type.
        header=src[src.rfind(b"\n",0,node.start_byte)+1:body.start_byte].decode("utf8","replace")
        if is_life and re.search(r"\b[A-Z][A-Z0-9_]+_APIENTRY\b",header):
            ty=re.search(r"\b(\w+)\s+\w+_APIENTRY\b",header)
            if ty:item["declaredResult"]=ty[1]
            item["restriction"]="foreign-calling-convention"
            return "",""
        if item.get("semantic"):
            # Only an unambiguous ordinary body, not a function try-block or
            # a shared conditional range, may acquire a second ABI.
            if not is_life and (not item["replace"] or not decl or decl.type!="function_declarator"):
                item["restriction"]="conditional-ast"
                return "",""
        if not item.get("semantic"):
            first=super().wrap(node,item,body)
            if first[0]:return first
        if is_life:
            if not decl or decl.type!="function_declarator" or "constexpr" in raw or "consteval" in raw:return "",""
            leaf=text(src,decl.child_by_field_name("declarator")).split("::")[-1]
            if not re.fullmatch(r"~?\w+",leaf):return "",""
            owner=next((a for a in parents(node) if a.type in ("class_specifier","struct_specifier")),None)
            if not owner or not owner.child_by_field_name("name") or text(src,owner.child_by_field_name("name"))!=leaf.lstrip("~"):return "",""
            phase="before" if leaf.startswith("~") else "after"
            item["frame"]=dict(owner=leaf.lstrip("~"),parameters=[],result="void",replace=False,phases=[phase])
            key="0x"+item["id"]+"ULL"
            if phase=="before":return f'{NS}lifecycle({key},{NS}self(this));',""
            return f'{NS}Constructed v2ctor_{item["id"]}{{{key},{NS}self(this)}};',""
        if (not decl or node.has_error or body.type!="compound_statement" or
            any(x in raw for x in ("constexpr","consteval","noreturn","volatile","...","#","friend ","__declspec","__stdcall")) or
            "operator" in sig or "&&" in ret or re.search(r"\bauto\b",ret) or
            any(a.type in ("template_declaration","function_definition","lambda_expression") for a in parents(node))):
            item["restriction"]="special-declaration"
            return "",""
        block=src[body.start_byte:body.end_byte]
        if ret!="void" and not re.search(rb"\breturn\b",block):return "",""
        if any(n.type.startswith("preproc_") for n in descendants(body)) or b"__func__" in block:
            item["restriction"]="conditional-body"
            return "",""
        scope=qualified(src,node)
        borrowed=ret.endswith(("&","*"))
        key="0x"+item["id"]+"ULL"
        resolved=self.db.resolve(ret,scope)
        projection=None
        verified_value=False
        if not borrowed and not resolved and not item["replace"] and hasattr(self,"checked_value"):
            resolved=self.checked_value(item,body)
            if not resolved:projection=self.projection(item,body)
            if resolved or projection:verified_value=True
        nullable=False
        if not borrowed and not (projection or resolved or item["replace"]) and hasattr(self,"nullable"):
            nullable=self.nullable(node,item,body)
            # Preserve established presence-only frames before considering a
            # full projection. A proof for one ABI must never widen another.
            if not nullable and hasattr(self,"optional_text") and self.optional_text(node,item,body):
                projection=("optional_text","","pal4.optional-text/1")
                verified_value=True
        if not borrowed and not (nullable or projection or resolved or ret=="std::string_view" or item["replace"]):
            item["restriction"]="requires-return-adapter"
            return "",""
        params=[]
        args=[]
        sources=[]
        indexes=[]
        plist=next((d.child_by_field_name("parameters") for d in [decl,*descendants(decl)] if d.type=="function_declarator"),None)
        if not plist:return "",""
        entries=[p for p in plist.named_children if p.type!="comment"]
        if len(entries)!=len(item["parameters"]):return "",""
        for p,entry in zip(item["parameters"],entries):
            if p["abi"]=="void":continue
            abi=compact(p["abi"])
            name=p["name"]
            pd=entry.child_by_field_name("declarator")
            if not name and pd:
                ids=[text(src,e) for e in descendants(pd) if e.type=="identifier"]
                if len(ids)==1:name=ids[0]
            if name and not re.fullmatch(r"[A-Za-z_]\w*",name):return "",""
            # A discarded argument has no live name; retain its position but
            # never synthesize C++ expressions from the type string.
            idx=len(args)
            if name and borrowed and abi==compact(ret) and not abi.startswith("const ") and not ret.endswith("*&"):
                indexes.append(idx)
                ptr="std::addressof("+name+")" if ret.endswith("&") else name
                sources.append("{"+str(idx)+"u,"+ptr+"}")
            args.append(NS+"bind("+name+(",true" if "&" in abi else "")+")" if name else NS+"Slot{}")
            params.append(dict(name=name,type=p["abi"],writable=bool(name and simple(p["type"]) and
                            "*" not in abi and "const" not in abi and p["type"]!="std::string_view")))
        typ=ret
        if borrowed and not indexes and ret.endswith("*") and hasattr(self,"loan"):
            source=self.loan(item,body,params)
            if source is not None:
                indexes.append(source)
                sources.append("{"+str(source)+"u,std::addressof("+params[source]["name"]+")}")
                item["evidence"]="clang-address"
        if borrowed and any(c.type=="type_qualifier" and text(src,c)=="const" for c in node.named_children):
            typ="const "+ret
        if borrowed and (ret.endswith("**") or ret.endswith("*&") or re.search(r"[()#;]",ret)):return "",""
        call="pal4_body_"+item["id"]
        argname="pal4_args_"+item["id"]
        prefix="auto "+call+"=[&]() -> "+typ+" {"
        tail="};if("+NS+"enabled("+key+")){"
        # Result-only domains cannot expose native handles or in/out arguments.
        # The V1 contract above still describes the real function unchanged.
        result_only=bool(projection and projection[0] in ("closed_tags","effect_state"))
        if result_only:params,args=[],[]
        if args:tail+=NS+"Slot "+argname+"[]={"+",".join(args)+"};"
        label=sig.replace("(anonymous)","@anon").split("(")[0].replace("@anon","(anonymous)")
        owner=label.rpartition("::")[0] if (node.parent.type=="field_declaration_list" and not re.search(r"\bstatic\b",raw)) or self.methods.get(label)=={True} else ""
        if result_only:owner=""
        obj=NS+"self(this)" if owner else NS+"Slot{}"
        route="borrowed" if borrowed else "invoke"
        if nullable:route="nullable_result"
        if projection:
            route="values::"+projection[0]
            for p in params:p["writable"]=False
        tail+="return "+NS+route+"<"+typ+">("+",".join([key,obj,argname if args else "nullptr",str(len(args)),call])
        if projection and projection[1]:tail+=","+projection[1]
        if borrowed:tail+=",{"+",".join(sources)+"}"
        tail+=");}return "+call+"();"
        can_replace=not borrowed or bool(sources)
        phases=["before","around","replace","after"] if can_replace else ["before","after"]
        frame=dict(owner=owner,parameters=params,result=typ,replace=can_replace,phases=phases)
        if projection:frame["valueCodec"]=projection[2]
        if nullable:
            item["evidence"]="clang-empty"
            frame["returnPolicy"]="presence-or-empty"
        if borrowed:
            frame["borrowFrom"]=indexes
            if not can_replace:
                frame.update(phases=["before","around","after"],returnPolicy="original-only")
        if resolved and resolved!=ret:frame["resolvedResult"]=resolved
        item["frame"]=frame
        if verified_value:item["evidence"]="clang-value"
        return prefix,tail
