"""P3: extend only when the active C++ definition and both platform witnesses agree."""
import hashlib
import json
import re
from .frames import NS
from .open_frames import OpenFrames, compact, split_args
from .weave import descendants, text


# Closed, statically backed label domains. Registered by Clang canonical
# record type and wire version, never by source path, API owner or function ID.
TAGGED_RESULTS={"pal4::portable::CombatViewAction": "pal4.focus-action/1"}


def scalar(name):
    # Plain char can differ in signedness between desktop and mobile.
    return bool(re.fullmatch(r"(?:bool|(?:signed|unsigned) char|(?:signed |unsigned )?(?:short|int|long long)|float|double)", name))


def codec(name, values, enums, depth=0):
    """Input is an absolute canonical C++ spelling, never a guessed unqualified alias."""
    if depth > 5:
        return False
    name = compact(name)
    if scalar(name) or name in ("std::basic_string<char>", "std::monostate"):
        return True
    if "::" in name and (name in values or name in enums):
        return True
    m = re.fullmatch(r"std::(array|vector|optional|pair|variant)<(.+)>", name)
    if not m:
        return False
    kind, inner = m.groups()
    parts = list(split_args(inner))
    if kind == "array":
        if len(parts) != 2 or not parts[1].isdigit() or int(parts[1]) > 4096:
            return False
        parts.pop()
    if kind == "vector" and parts == ["bool"]:
        return False
    if kind != "variant" and len(parts) != (2 if kind == "pair" else 1):
        return False
    return all(codec(p, values, enums, depth + 1) for p in parts)


class Witnesses:
    def __init__(self, path):
        data = json.loads(path.read_bytes())
        if data["format"] != 1 or not data["complete"] or any(t.get("errors") for t in data["translationUnits"]):
            raise ValueError("P3 requires a complete semantic database")
        self.sites, self.files = data["sites"], data["files"]

    def lookup(self, item, source, platforms, sha, body):
        # A line-only move is a hint while scanning the *previous* catalog.
        # Accept it only after the current parser independently reproduces
        # the stable id, source, full signature, exact byte offset of the
        # body and literal Clang witnesses on both targets below.
        site = self.sites.get(item["id"])
        file = self.files.get(source)
        if (not file or sha != file["sourceHash"] or not site or site["source"] != source or
                site["signature"] != item["signature"] or site["status"] not in ("matched", "relocated-hint") or
                set(platforms) != {"android", "windows"}):
            return []
        defs = [file["definitions"][i] for i in site["definitionIndices"]]
        if (not defs or len({(d["body"], d["close"]) for d in defs}) != 1 or
                any(not d["literal"] or d["functionTry"] or d["local"] or d["result"]["volatile"]
                    or d["body"] != body for d in defs) or
                {p for d in defs for p in d["platforms"]} != set(platforms)):
            return []
        return defs


def permitted_address(defs, block, params):
    # The original must already return the same address on every explicit return.
    # Do not generalize T& -> T* to unrelated in/out parameters, temporaries, or const refs.
    names = re.findall(rb"\breturn\s+&\s*([a-zA-Z_]\w*)\s*;", block)
    if (len(set(names)) != 1 or len(names) != len(re.findall(rb"\breturn\b", block)) or
            b"#" in block or b"/*" in block or b"//" in block or b'"' in block):
        return None
    name = names[0].decode("ascii")
    indices = [i for i, p in enumerate(params) if p["name"] == name]
    if len(indices) != 1 or not defs:
        return None
    index = indices[0]
    types = set()
    for d in defs:
        if len(d["parameters"]) != len(params):
            return None
        p, result = d["parameters"][index], d["result"]
        if (p["name"] != name or p["kind"] != "LVALUEREFERENCE" or result["kind"] != "POINTER"
                or p["pointeeConst"] or result["pointeeConst"] or p["pointee"] != result["pointee"]):
            return None
        types.add(compact(p["pointee"]))
    if len(types) != 1:
        return None
    t = types.pop()
    if not scalar(t) and not (t.startswith("std::array<") and codec(t, set(), set())):
        return None
    return index


class SemanticFrames(OpenFrames):
    def __init__(self, *args, db, witnesses, platforms):
        super().__init__(*args, db=db)
        self.witnesses = witnesses
        self.platforms = platforms
        self.sha = hashlib.sha256(self.src).hexdigest()

    def projection(self, item, body):
        # Only call sites with a concrete host bound. Never generalize these
        # checks to borrowed spans, arbitrary scene roles or owner state.
        defs = self.evidence(item, body.start_byte)
        if not defs:
            return None
        results = {compact(d["result"]["canonical"]) for d in defs}
        # Values only, never a device pointer, frame, matrix pointer, or alias.
        # Clang stores no size for records. The header enforces shape on every TU.
        value_types = {"rw::V3d": (12,"vector3","pal4.vector3/1"),
                       "rw::Matrix": (64,"affine3","pal4.affine3/1"),
                       "rw::RGBA": (4,"rgba8","pal4.rgba8/1")}
        decl = compact(item.get("return",""))
        # Plain zero-argument state getters only. Particle-producing functions
        # can depend on transient resources or validate effect-specific input.
        state="pal4::portable::EffectRenderState"
        if results=={state} and decl in (state,"::"+state,"EffectRenderState"):
            if not item["signature"].endswith("()const"):
                return None
            for d in defs:
                r=d["result"]
                if (d["kind"]!="CXX_METHOD" or d["parameters"]!=[] or d["close"]!=body.end_byte-1
                        or r["kind"]!="RECORD" or r.get("const") is not False or r["volatile"]
                        or r.get("size") not in (None,40)):
                    return None
            return ("effect_state","","pal4.effect-render-state/1")
        if len(results)==1:
            exact=next(iter(results))
            if exact in TAGGED_RESULTS and decl in (exact, "::"+exact, exact.rsplit("::",1)[-1]):
                for d in defs:
                    r=d["result"]
                    if (d["kind"] not in ("CXX_METHOD","FUNCTION_DECL") or d["close"]!=body.end_byte-1
                            or r["kind"]!="RECORD" or r.get("const") is not False or r["volatile"]
                            or r.get("size") not in (None,20,40)):
                        return None
                return ("closed_tags","",TAGGED_RESULTS[exact])
        if decl in value_types:
            size, route, codec_name = value_types[decl]
            # RGBA8 is a pure result contract, not a method/owner interface.
            if route == "rgba8" and any(d["kind"] != "FUNCTION_DECL" for d in defs):
                return None
            if results != {decl}:
                return None
            for d in defs:
                r = d["result"]
                if (d["kind"] not in ("CXX_METHOD","FUNCTION_DECL") or d["close"] != body.end_byte-1
                        or r["kind"] != "RECORD" or r.get("const") is not False or r["volatile"]
                        or r.get("size") not in (None,size)):
                    return None
            return (route,"",codec_name)
        sig = item["signature"]
        if results == {"std::vector<pal4::portable::DrawAppearance>"} and re.fullmatch(
                r"pal4::portable::Effect(?:SequenceAnim|Cylinder|Thunder|Strip|Billboard)::Appearance\(\)const",sig):
            block = text(self.src, body)
            size = re.search(r"return std::vector<DrawAppearance>\(((?:Mesh\(\)|impl_->mesh)\.draws\.size\(\)),", block)
            if size:
                return ("appearance", "[&](){return "+size[1]+";}", "pal4.draw-appearance/1")
        if results == {"std::optional<pal4::portable::FloorHit>"}:
            if sig == "pal4::portable::FindFloor(const CollisionMesh&,Point3,float,float)":
                bound, top = "mesh.floor.size()", "false"
            elif sig == "pal4::portable::FindFloorFromAbove(std::span<const CollisionTriangle>,Point3,float,float)":
                bound, top = "triangles.size()", "true"
            else:
                return None
            names = ["mesh" if top=="false" else "triangles","position","above","below"]
            if all([p["name"] for p in d["parameters"]] == names for d in defs):
                return ("floor_query",bound+",position,above,below,"+top,"pal4.floor-hit/1")
        return None

    def evidence(self, item, offset):
        return self.witnesses.lookup(item, self.path, self.platforms, self.sha, offset)

    def nullable(self,node,item,body):
        # Presence is the entire guest-visible payload. Do not treat PODs,
        # vectors, spans, custom deleters or raw handles as nullable owners.
        decl=compact(item["return"])
        match=re.fullmatch(r"std::(optional|shared_ptr|unique_ptr)<((?:const )?(?:::)?[\w:]+)>",decl)
        if not match or any(x.type=="type_qualifier" for x in node.named_children):
            return False
        kind=match[1]
        defs=self.evidence(item,body.start_byte)
        if not defs or any(d["kind"] not in ("CXX_METHOD","FUNCTION_DECL") or
                           d["result"]["kind"]!="RECORD" or d["close"]!=body.end_byte-1 for d in defs):
            return False
        spellings={re.sub(r"std::__(?:ndk1|1)::","std::",compact(d["result"]["canonical"])) for d in defs}
        if len(spellings)!=1 or not next(iter(spellings)).startswith("std::"+kind+"<"):
            return False
        # A lambda/local method's return is not evidence for the enclosing function.
        # nullopt is disengaged; optional<T*> containing nullptr is not.
        accepted={"{}", "std::nullopt" if kind=="optional" else "nullptr"}
        for n in descendants(body):
            if n.type!="return_statement" or len(n.named_children)!=1:continue
            parent=n.parent
            while parent!=body and parent.type in ("compound_statement","if_statement","else_clause",
                                                     "switch_statement","case_statement","catch_clause","try_statement"):
                parent=parent.parent
            if parent==body and compact(text(self.src,n.named_children[0])).replace(" ","") in accepted:
                return True
        return False

    def optional_text(self, node, item, body):
        # Different libc++ / MS-STL pretty printers may preserve the standard
        # alias. This is not permission to strip an arbitrary template prefix.
        if compact(item["return"])!="std::optional<std::string_view>" or any(
                c.type=="type_qualifier" for c in node.named_children):
            return False
        defs=self.evidence(item,body.start_byte)
        if not defs:
            return False
        valid={"std::optional<std::string_view>",
               "std::optional<std::basic_string_view<char>>",
               "std::optional<std::basic_string_view<char,std::char_traits<char>>>"}
        for d in defs:
            r=d["result"]
            if (d["kind"] not in ("FUNCTION_DECL","CXX_METHOD") or d["close"]!=body.end_byte-1
                    or r["kind"]!="RECORD" or r.get("const") or r["volatile"]):
                return False
            canonical=re.sub(r"std::__(?:ndk1|1)::","std::",compact(r["canonical"]))
            if canonical not in valid:
                return False
        return True

    def checked_value(self, item, body):
        defs = self.evidence(item, body.start_byte)
        if not defs or any(d["kind"] not in ("FUNCTION_DECL", "CXX_METHOD") for d in defs):
            return None
        if len({(d["result"]["kind"], d["result"]["size"]) for d in defs}) != 1:
            return None
        ret = item["return"]
        if re.search(r"uintptr|intptr|[&*()]|^(?:const|volatile)\b", ret):
            return None
        results = {compact(d["result"]["canonical"]) for d in defs}
        if len(results) != 1:
            return None
        t = results.pop()
        if codec(t, self.db.values, self.db.enums):
            return t
        return None

    def loan(self, item, body, params):
        source = permitted_address(self.evidence(item, body.start_byte),
                                   self.src[body.start_byte:body.end_byte], params)
        if source is None:
            return None
        # A nested lambda or shadowed declaration is not a parameter-origin proof.
        returns = [n for n in descendants(body) if n.type=="return_statement"]
        if len(returns)!=1 or returns[0].parent!=body:
            return None
        return source

    def life(self, item, offset):
        defs = self.evidence(item, offset)
        if not defs or item["return"] != "constructor/destructor":
            return ""
        first = defs[0]
        if any((d["kind"],d["name"],d["owner"]) !=
               (first["kind"],first["name"],first["owner"]) for d in defs):
            return ""
        if (first["kind"] not in ("CONSTRUCTOR","DESTRUCTOR") or
                first["name"].lstrip("~") != first["owner"] or
                re.search(rb"\b(?:constexpr|consteval)\b", self.src[first["start"]:offset])):
            return ""
        before = first["kind"] == "DESTRUCTOR"
        item["frame"] = dict(owner=first["owner"], parameters=[], result="void",
                             replace=False, phases=["before" if before else "after"])
        item["evidence"] = "clang-lifetime"
        key = "0x" + item["id"] + "ULL"
        if before:
            return f"{NS}lifecycle({key},{NS}self(this));"
        return f'{NS}Constructed v2ctor_{item["id"]}{{{key},{NS}self(this)}};'

    def wrap(self, node, item, body):
        pair = super().wrap(node, item, body)
        if not pair[0] and item["return"] == "constructor/destructor" and not item.get("declaredResult"):
            return self.life(item, body.start_byte), ""
        return pair


def loan_upgrade(old, new):
    """Only a read-only result loan may gain selection, never revoke an existing phase."""
    if (not old or not new or old.get("borrowFrom") != [] or old["replace"]
            or old["phases"] != ["before", "after"] or not new.get("borrowFrom") or not new["replace"]
            or new["phases"] != ["before", "around", "replace", "after"]):
        return False
    indices = new["borrowFrom"]
    if len(indices)!=1 or type(indices[0]) is not int or not 0 <= indices[0] < len(new["parameters"]):
        return False
    if not new["parameters"][indices[0]]["type"].endswith("&") or not new["result"].endswith("*"):
        return False
    ignore = {"fingerprint", "compatibleFingerprints", "borrowFrom", "phases", "replace"}
    def rest(frame):
        return {k: v for k, v in frame.items() if k not in ignore}
    return rest(old) == rest(new)
