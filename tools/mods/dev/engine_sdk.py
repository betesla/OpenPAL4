"""Read the engine-generated function surface. No compiler, VM or game required."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys

RESERVED = set("""
    init modFrame modNext modSetting modWasm modService pal4_frame this true false null
    break case catch class const continue debugger default delete do else enum export extends
    finally for function if import in instanceof new return super switch throw try typeof var
    void while with yield await implements interface let package private protected public static
    auto char double extern float goto inline int long register restrict short signed sizeof
    struct typedef union unsigned volatile
""".split())


def quote(value):
    return json.dumps(value, ensure_ascii=True)


def phases(row):
    frame = row.get("frame", {})
    return frame.get("phases") or (["before", "after", "around", "replace"] if frame.get("replace")
                                   else ["before", "after"])


def channels(row):
    return [*row.get("sites", {}), *(["frame"] if row.get("frame") and "frame" not in row["sites"] else [])]


class TypeMap(dict):
    def __init__(self, values=(), aliases=None, enums=(), scope="", abi=1):
        super().__init__(values); self.aliases=aliases or {}; self.enums=set(enums); self.scope=scope; self.abi=abi


def resolve_name(name, types, scope=""):
    names=set(types) | set(getattr(types,"aliases",{})) | set(getattr(types,"enums",()))
    if name in names:return name
    parts=(scope or getattr(types,"scope","")).split("::")
    for i in range(len(parts),0,-1):
        candidate="::".join(parts[:i]+[name])
        if candidate in names:return candidate
    return name


def template_args(value):
    items=[];depth=0;start=0
    for i,ch in enumerate(value):
        if ch=="<":depth+=1
        elif ch==">":depth-=1
        elif ch=="," and depth==0:items.append(value[start:i].strip());start=i+1
    items.append(value[start:].strip());return items


def ts_type(cpp, types, scope="", seen=None):
    """Mirror JSON frame transport; unknown types remain explicit unknown."""
    seen=set() if seen is None else seen
    name=" ".join(re.sub(r"\b(const|volatile|class|struct)\b", "", cpp).split())
    if name.endswith(("&","*")):
        base=resolve_name(name.rstrip("&* ").strip(),types,scope)
        # bind() borrows reflected objects, but sequences and numbers are
        # transported as JSON values even when the native input is a T&.
        if name.endswith("&") and "*" not in name:
            value=ts_type(base,types,scope,seen.copy())
            if value!="unknown" and not value.startswith("Records["):
                if value.startswith("Handle<"):return "unknown"
                return value
        return "Handle<"+quote(base)+">"
    match=re.fullmatch(r"std::(optional|vector|array|pair|tuple|variant)<(.+)>",name)
    if match:
        kind,inner=match.groups();args=template_args(inner)
        if kind=="array":args=args[:1]
        converted=[ts_type(x,types,scope,seen.copy()) for x in args]
        if kind=="optional":return converted[0]+" | null"
        if kind in ("vector","array"):return "Array<"+converted[0]+">"
        if kind in ("pair","tuple"):return "["+", ".join(converted)+"]"
        return " | ".join("{index: "+str(i)+"; value: "+value+"}" for i,value in enumerate(converted))
    if name=="std::monostate":return "null"
    resolved=resolve_name(name,types,scope)
    aliases=getattr(types,"aliases",{})
    if resolved in aliases and resolved not in seen:
        return ts_type(aliases[resolved],types,resolved.rpartition("::")[0],seen|{resolved})
    if resolved in getattr(types,"enums",()):return "number"
    if resolved in types:return "Records["+quote(resolved)+"]"
    basic=name.removeprefix("std::")
    if basic=="void":return "null"
    if basic=="bool":return "boolean"
    if basic in ("string","string_view","basic_string<char>"):return "string"
    if re.fullmatch(r"u?int64_t|(?:unsigned |signed )?long long(?: int)?|size_t|u?intptr_t|ptrdiff_t",basic):return "Int64"
    if re.fullmatch(r"(?:signed |unsigned )?long(?: int)?",basic):return "number | Int64"
    if re.fullmatch(r"u?int(?:8|16|32)_t|float|double|long double|char\d*_t|(?:signed |unsigned )?(?:int|char|short|short int)|unsigned|signed",basic):return "number"
    return "unknown"


def fields_of(info):
    return info.get("fields", [])


def tuple_type(params, types, scope=""):
    return "[" + ", ".join(ts_type(p["type"], types, scope) for p in params) + "]"


def readable_params(frame):
    for i, p in enumerate(frame["parameters"]):
        # Mesh/span storage is the host validation source, not a guest array.
        if frame.get("valueCodec")=="pal4.rgba8/1":continue  # result only; no pointer or array reads
        if frame.get("valueCodec")=="pal4.floor-hit/1" and i==0:continue
        if p.get("name"):yield i,p


def bindings(types, root, frame=None, phase=None):
    """Generate a bounded, reachable type closure instead of a 30k-function ambient global."""
    visited_aliases=set()
    reachable = TypeMap(aliases=getattr(types,"aliases",{}),enums=getattr(types,"enums",()),scope=root,abi=getattr(types,"abi",1))
    def visit(name, scope=root):
        name = " ".join(re.sub(r"\b(const|volatile|class|struct)\b", "", name).split()).rstrip("*& ")
        sequence = re.fullmatch(r"std::(optional|vector|array|pair|tuple|variant)<(.+)>",name)
        if sequence:
            kind, inner = sequence.groups()
            args=template_args(inner)
            for item in (args[:1] if kind=="array" else args): visit(item,scope)
            return
        name=resolve_name(name,types,scope)
        if name in getattr(types,"aliases",{}):
            if name not in visited_aliases:
                visited_aliases.add(name);visit(types.aliases[name],name.rpartition("::")[0])
            return
        if name not in types or name in reachable:
            return
        if len(reachable) >= 128:
            raise ValueError("Type graph exceeds 128 objects; inspect a smaller site")
        info = reachable[name] = types[name]
        for field in fields_of(info):
            visit(field["type"],name)
        for method in info.get("methods", []):
            visit(method["result"],name)
            for param in method["parameters"]:
                visit(param["type"],name)
    visit(root)
    if frame:
        if not frame.get("valueCodec"):visit(frame.get("resolvedResult",frame["result"]))
        for _,p in readable_params(frame):
            visit(p["type"])

    lines = [
        'type Int64 = `${bigint}`;',
        'type Handle<K extends string> = number & {readonly __pal4Kind: K};',
        'type Owned<K extends string> = Handle<K> & {readonly __pal4Owned: true};',
        "type Records = {"
    ]
    for name, info in reachable.items():
        lines.append("  " + quote(name) + ": {")
        for field in fields_of(info):
            lines.append("    " + ("" if field["writable"] else "readonly ") + quote(field["name"]) +
                         ": " + ts_type(field["type"], reachable, name) + ";")
        lines.append("  };")
    lines.append("};")
    codec=(frame or {}).get("valueCodec")
    if codec=="pal4.draw-appearance/1":
        lines.extend([
            "type DrawUv = [number, number, number, number, number, number];",
            "// One row per mesh draw. RGBA components must be finite and in [0, 1].",
            "type DrawAppearanceValue = {visible: boolean; color: [number, number, number, number];",
            "  uv: [DrawUv, DrawUv]; sort_distance: number | null; modulate_material: boolean | null;",
            "  preserve_native_uv: boolean};"])
    elif codec=="pal4.floor-hit/1":
        lines.extend(["// Triangle index and height must be inside the current floor query.",
                      "type FloorHitValue = {position: [number, number, number]; triangle: number};"])
    elif codec=="pal4.effect-render-state/1":
        lines.extend([
            "// Zero, one, source color/alpha, destination color/alpha (each followed by its inverse).",
            "type EffectFactor = 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9;",
            "type EffectStateValue = {source: EffectFactor; destination: EffectFactor;",
            '  blend: boolean; depthTest: boolean; depthWrite: boolean; cull: 1 | 2 | 3; particle: "none"};',
        ])
    elif codec=="pal4.focus-action/1":
        lines.extend([
            "// Result only. target is a uint32 encounter token, zero for none. Does not retarget the actual skill.",
            'type FocusActionValue = {kind: ""; stage: ""; target: 0}',
            '  | {kind: "defend" | "flee"; stage: "perform"; target: 0}',
            '  | {kind: "attack"; stage: "protect" | "approach" | "perform" | "return"; target: number}',
            '  | {kind: "magic" | "item"; stage: "perform"; target: number}',
            '  | {kind: "stunt"; stage: "perform" | "return"; target: number};',
        ])
    elif codec=="pal4.rgba8/1":
        lines.append("// Result only. Red, green, blue, alpha; integers in [0,255], not normalized floats.")
        lines.append("type Rgba8Value = [number, number, number, number];")
    elif codec in ("pal4.vector3/1","pal4.affine3/1"):
        lines.append("// finite f32, edited components in [-1e6,1e6]; native memory is not exposed")
        lines.append("type Vector3Value = [number, number, number];")
        if codec=="pal4.affine3/1":
            lines.append("// right, up, at, pos; a non-degenerate basis is required; no matrix flags")
            lines.append("type Affine3Value = [Vector3Value, Vector3Value, Vector3Value, Vector3Value];")
    elif codec=="pal4.optional-text/1":
        lines.append("// UTF-8 text, lower-case hex bytes, or null (absent). No NULs, <= 16384 bytes.")
    elif codec:
        raise ValueError("Unsupported result codec: "+str(codec))
    lines.append("type Call = {")

    def request(op, extra="", returns="unknown"):
        lines.append('  (token: number, request: {op: "' + op + '"' + extra + "}): " + returns + ";")

    if frame:
        if root and root in types:
            request("self", returns="Handle<" + quote(root) + ">")
        for i,p in readable_params(frame):
            t = ts_type(p["type"], reachable)
            if codec=="pal4.floor-hit/1" and i==1:t="[number, number, number]"
            request("get", f"; index: {i}", t)
            if p["writable"] and phase != "after":
                request("set", f"; index: {i}; value: {t}")
        result = ts_type(frame.get("resolvedResult",frame["result"]), reachable)
        if codec=="pal4.draw-appearance/1":result="Array<DrawAppearanceValue>"
        if codec=="pal4.floor-hit/1":result="FloorHitValue | null"
        if codec=="pal4.effect-render-state/1":result="EffectStateValue"
        if codec=="pal4.focus-action/1":result="FocusActionValue"
        if codec=="pal4.rgba8/1":result="Rgba8Value"
        if codec=="pal4.vector3/1":result="Vector3Value"
        if codec=="pal4.affine3/1":result="Affine3Value"
        if codec=="pal4.optional-text/1":result="string | {hex: string} | null"
        policy=frame.get("returnPolicy")
        if policy=="presence-or-empty":result="boolean"
        borrowed=frame.get("borrowFrom")
        if borrowed is not None and frame.get("result","").rstrip().endswith(("&","*")):
            result = "{fromArg: number; handle?: number}"
        if phase in (None, "after", "around", "replace"):
            request("result", returns=result)
        if frame.get("replace",False):
            if phase in (None,"around","replace","after"):
                writable = (" | ".join("{fromArg: "+str(i)+"}" for i in borrowed) if borrowed else result)
                if policy=="presence-or-empty":writable="false"
                if borrowed is None or borrowed:
                    request("return", "; value: " + writable, "null")
        if frame.get("replace",False) or policy=="original-only":
            if phase in (None,"around","replace"):
                request("original", returns=result if policy or codec in ("pal4.optional-text/1","pal4.vector3/1","pal4.affine3/1","pal4.rgba8/1","pal4.focus-action/1","pal4.effect-render-state/1") else "null")
            if getattr(types,"abi",1)<2 and phase in (None,"around"):
                request("next", returns=result)

    for name, info in reachable.items():
        handle = "; handle: Handle<" + quote(name) + ">"
        owned = "Owned<" + quote(name) + ">"
        if info.get("factory",True):
            request("create", handle + "; args?: []", owned)
            request("destroy", "; handle: " + owned)
        for field in fields_of(info):
            args = handle + "; field: " + quote(field["name"])
            t = ts_type(field["type"], reachable, name)
            request("read", args, t)
            if field["writable"]:
                request("write", args + "; value: " + t)
        for method in info.get("methods", []):
            args = handle + "; method: " + quote(method["name"])
            request("call", args + "; args: " + tuple_type(method["parameters"], reachable, name),
                    ts_type(method["result"], reachable, name))
    lines.append("};")
    return "\n".join(lines)


def frame_source(row, types, handler, phase, language):
    f = row["frame"]
    op = {"around": "next", "replace": "original", "after": "result"}.get(phase)
    if phase == "before":
        op = "get" if any(readable_params(f)) else ("self" if f.get("owner") in types else None)
    if phase == "around" and getattr(types,"abi",1)>=2: op=None
    request = {"op":op}
    if op == "get":
        request["index"] = next(readable_params(f))[0]
    note={"original-only":"Exactly one next or original is required in around; no return override.",
          "presence-or-empty":"Result is presence only. Return false for empty; never synthesize true."}.get(f.get("returnPolicy"))
    if f.get("valueCodec")=="pal4.effect-render-state/1":
        note="Result only: source/destination 0..9, blend/depthTest/depthWrite booleans, cull 1..3, particle 'none'."
    if f.get("valueCodec")=="pal4.focus-action/1":
        note="Result only: {kind,stage,target}. Closed labels, uint32 presentation token. No task or self."
    if f.get("valueCodec")=="pal4.rgba8/1":
        note="Result only: [red,green,blue,alpha], four integer bytes (0..255)."
    if language == "wasm":
        lines = [f"int {handler}(int token) {{"]
        if note:lines.append("    // "+note)
        if phase=="around" and getattr(types,"abi",1)>=2:
            lines.append("    pal4_next(token);")
        if op:
            lines += [
                "    const char request[] = " + quote(json.dumps(request, separators=(",", ":"))) + ";",
                "    char response[4096];",
                "    int bytes = pal4_frame(token, request, sizeof(request)-1, response, sizeof(response));",
                "    if (bytes < 0) __builtin_trap();",
                "    // response[0..bytes) is UTF-8 JSON, not a NUL-terminated string."
            ]
        return "\n".join([*lines, "    return token;", "}"]) + "\n"
    lines = [f"function {handler}(token: number): number {{"]
    if note:lines.append("    // "+note)
    typed = bindings(types, f.get("owner",""), f, phase)
    lines.extend("    " + line for line in typed.splitlines())
    lines.append("    const frame = modFrame as Call;")
    if phase=="around" and getattr(types,"abi",1)>=2:
        lines.append("    modNext(token);")
    if op:
        lines.append("    const observed = frame(token, " + json.dumps(request) + ");")
    lines.extend(["    return token;", "}"])
    return "\n".join(lines) + "\n"


class Surface:
    def __init__(self, path):
        raw = Path(path).read_bytes()
        doc = json.loads(raw)
        self.digest = hashlib.sha256(raw).hexdigest()
        self.semantic = None
        semantic_path = Path(path).with_name("semantic.json")
        if semantic_path.is_file():
            semantic = json.loads(semantic_path.read_bytes())
            if semantic.get("catalogHash") != self.digest:
                raise ValueError("semantic.json does not match functions.json")
            if semantic.get("format") != 1 or not isinstance(semantic.get("sites"), dict):
                raise ValueError("Invalid semantic.json")
            self.semantic = semantic
        self.version = doc["format"]
        self.types = TypeMap(doc.get("types", {}),doc.get("aliases", {}),doc.get("enums", []),abi=doc.get("openAbi",1))
        self.rows = {}
        for row in doc["functions"]:
            key = row["id"]
            if not re.fullmatch("[a-f0-9]{16}", key) or key in self.rows:
                raise ValueError("Expected unique 16-hex engine function IDs")
            self.rows[key] = row
        self.index = {key:(row["signature"] + " " + row["source"] + " " +
                           (row.get("frame") or {}).get("owner","") + " " + key).casefold()
                      for key,row in self.rows.items()}

    def summary(self):
        return dict(format=self.version, sha256=self.digest, functions=len(self.rows),
                    frames=sum(1 for row in self.rows.values() if row.get("frame")),
                    types=len(self.types), semantic=bool(self.semantic),
                    semanticComplete=self.semantic.get("complete",False) if self.semantic else None)

    def search(self, query="", kind="function", channel="", platform="", offset=0, limit=20):
        if type(offset) is not int or offset<0 or type(limit) is not int or not 1<=limit<=100:
            raise ValueError("Expected offset >= 0, limit 1..100")
        if not isinstance(query,str) or len(query)>256:
            raise ValueError("Expected a short search expression")
        words = query.casefold().split()
        result = []
        total = 0
        if kind == "type":
            if channel or platform:
                raise ValueError("Channel and platform filters apply only to functions")
            for name, info in sorted(self.types.items()):
                text = " ".join([name, *(f["name"] for f in fields_of(info)),
                                 *(m["name"] for m in info.get("methods", []))]).casefold()
                if not all(word in text for word in words):
                    continue
                if offset <= total < offset+limit:
                    result.append(dict(id=name, fields=len(fields_of(info)), methods=len(info.get("methods", []))))
                total += 1
        elif kind == "function":
            for key, text in self.index.items():
                if not all(word in text for word in words):
                    continue
                row = self.rows[key]
                if (channel and channel not in channels(row)) or (platform and platform not in row["platforms"]):
                    continue
                if offset <= total < offset+limit:
                    result.append(dict(id=key, signature=row["signature"], source=row["source"], line=row["line"],
                                       platforms=row["platforms"], channels=channels(row)))
                total += 1
        else:
            raise ValueError("kind must be function or type")
        return dict(surface=self.digest, total=total, items=result,
                    next=offset+limit if total>offset+limit else None)

    def function(self, key):
        if key not in self.rows:
            raise ValueError("Unknown native function ID: " + str(key))
        return self.rows[key]

    def inspect(self, key):
        if key in self.types:
            return dict(kind="type", id=key, object=self.types[key], surface=self.digest)
        row = self.function(key)
        owner = (row.get("frame") or {}).get("owner","")
        return dict(kind="function", function=row, object=self.types.get(owner), surface=self.digest,
                    audit=self.audit(key))

    def audit(self, key):
        row=self.function(key)
        evidence=self.semantic.get("sites",{}).get(key) if self.semantic else None
        frame=row.get("frame") or {}
        file_evidence=(self.semantic or {}).get("files",{}).get(row.get("source"),{})
        declared=channels(row) if not row.get("retired") else []
        alternatives=[]
        if declared: alternatives.append({"kind":"available-channels","channels":declared})
        if not frame and declared: alternatives.append({"kind":"numeric-slot","channels":declared})
        if not declared: alternatives.append({"kind":"trusted-source-extension","available":False,
                                              "reason":"requires independent native build and trust"})
        return {"id":key,"surface":self.digest,"semanticAvailable":evidence is not None,
                "semanticComplete":self.semantic.get("complete",False) if self.semantic else None,
                "restriction":row.get("restriction") or (evidence or {}).get("restriction") or None,
                "retired":row.get("retired") or None,"reason":(evidence or {}).get("reason") or None,
                "status":(evidence or {}).get("status") or "unverified",
                "declaredPlatforms":row.get("platforms",[]),
                "observedPlatforms":(evidence or {}).get("observed",[]),
                "sourceHash":file_evidence.get("sourceHash"),
                "sourcePlatforms":file_evidence.get("platforms",[]),
                "platformEvidence":"compiler semantic observations, not runtime execution",
                "channels":declared,"phases":phases(row) if frame else [],
                "returnPolicy":frame.get("returnPolicy"),"valueCodec":frame.get("valueCodec"),"generatorEvidence":row.get("evidence"),
                "compatibleFingerprints":frame.get("compatibleFingerprints",[]),
                "borrowFrom":frame.get("borrowFrom"),"resolvedResult":frame.get("resolvedResult",frame.get("result")),
                "alternatives":alternatives,"source":row.get("source"),"line":row.get("line")}

    def declarations(self, key):
        if key in self.types:
            suffix = hashlib.sha256(key.encode()).hexdigest()[:16]
            text = bindings(self.types, key)
        else:
            row = self.function(key)
            suffix = key
            f = row.get("frame")
            if f:
                allowed = phases(row)
                text = bindings(self.types,f.get("owner",""),f,allowed[0] if len(allowed)==1 else None)
            else:
                text = "type Channel = " + " | ".join(map(quote,channels(row))) + ";\n" + \
                       "type SlotHandler = (word: number) => number;"
        ns = "Pal4Site_" + suffix
        dts = "// Surface " + self.digest + "\ndeclare namespace " + ns + " {\n" + \
              "\n".join("  " + line for line in text.splitlines()) + "\n}\n"
        return dict(surface=self.digest, namespace=ns, declaration=dts)

    def export_plan(self, plan, folder):
        """Emit types only for the ABI that the signed native plan accepted."""
        ids = set()
        for target in plan["lock"]["hooks"]:
            if not target.startswith("@engine/native::"):
                continue
            key, channel = target.removeprefix("@engine/native::").removesuffix("(i32)->i32").split(".")
            row = self.function(key)
            site = row.get("frame") if channel=="frame" else row["sites"].get(channel)
            actual = plan["engineFunctions"][target]
            if not site or site["target"]!=target or site["fingerprint"]!=actual["fingerprint"]:
                raise ValueError("SDK does not describe the active native ABI: " + target)
            ids.add(key)
        if ids:
            folder.mkdir()
            for key in sorted(ids):
                path = folder / (key + ".d.ts")
                path.write_text(self.declarations(key)["declaration"],encoding="utf-8")
        return sorted(ids)

    def hook(self, key, channel="", phase="", handler="", language="ts"):
        row = self.function(key)
        if row.get("retired"): raise ValueError("Retired engine function cannot generate a hook")
        if not channel:
            channel = "frame" if row.get("frame") else "enter"
        if channel not in channels(row):
            raise ValueError("No such channel on this function")
        if language not in ("ts", "wasm"):
            raise ValueError("language must be ts or wasm")
        handler = handler or "on_" + key + "_" + channel
        if not re.fullmatch("[a-zA-Z_][a-zA-Z0-9_]{0,95}",handler) or handler in RESERVED:
            raise ValueError("Expected a portable, non-reserved handler name")
        if channel=="frame":
            options = phases(row)
            phase = phase or options[0]
            if phase not in options:
                raise ValueError("Unsupported frame phase: " + phase)
            site = row["frame"]
            source = frame_source(row,self.types,handler,phase,language)
        else:
            required = {"result":"after","exit":"after","replace":"replace"}.get(channel,"before")
            if phase and phase != required:
                raise ValueError("Expected " + required + " for this slot")
            phase = required
            site = row["sites"][channel]
            source = (f"function {handler}(word: number): number {{ return word; }}\n" if language=="ts"
                      else f"int {handler}(int word) {{ return word; }}\n")
        if site["target"] != f"@engine/native::{key}.{channel}(i32)->i32" or not re.fullmatch(
                "[a-f0-9]{64}",site["fingerprint"]):
            raise ValueError("Invalid target or fingerprint")
        hook = dict(target=site["target"], fingerprint=site["fingerprint"], handler=handler, phase=phase)
        return dict(surface=self.digest, language=language, hook=hook, source=source, platforms=row["platforms"],
                    warning="A successful legacy replacement suppresses the original body." if channel=="replace" else "")


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--surface",type=Path,required=True)
    sub = cli.add_subparsers(dest="command",required=True)
    sub.add_parser("summary")
    search = sub.add_parser("search")
    search.add_argument("query",nargs="?",default="")
    search.add_argument("--kind",default="function",choices=["type","function"])
    search.add_argument("--channel",default="")
    search.add_argument("--platform",default="")
    search.add_argument("--offset",type=int,default=0)
    search.add_argument("--limit",type=int,default=20)
    for name in ("inspect","audit","types","hook"):
        parser = sub.add_parser(name)
        parser.add_argument("id")
        if name=="types":
            parser.add_argument("--out",type=Path)
        if name=="hook":
            for option in ("channel","phase","handler","language"):
                parser.add_argument("--"+option, default="ts" if option=="language" else "")
    args = vars(cli.parse_args())
    try:
        sdk = Surface(args.pop("surface"))
        command = args.pop("command")
        key = args.pop("id",None)
        out = args.pop("out",None)
        if command=="summary":
            data = sdk.summary()
        elif command=="search":
            data = sdk.search(**args)
        elif command=="inspect":
            data = sdk.inspect(key)
        elif command=="audit":
            data = sdk.audit(key)
        elif command=="types":
            data = sdk.declarations(key)
            if out:
                out.write_text(data["declaration"],encoding="utf-8")
                data = dict(namespace=data["namespace"],path=str(out))
        else:
            data = sdk.hook(key,**args)
        print(json.dumps(data, ensure_ascii=False, indent=2))
    except (ValueError, KeyError, TypeError, OSError) as exc:
        print(str(exc), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
