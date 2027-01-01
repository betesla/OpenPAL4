"""Instrument supplied C++ units; optionally consume source-locked Clang proofs."""
import hashlib
import json
import re
from tree_sitter import Language, Parser
import tree_sitter_cpp

LANGUAGE = Language(tree_sitter_cpp.language())
PARSER = Parser(LANGUAGE)
SCALAR = re.compile(r"^(?:bool|char|signed char|unsigned char|short|short int|unsigned short|unsigned short int|int|signed|signed int|unsigned|unsigned int|long|long int|unsigned long|unsigned long int|long long|long long int|unsigned long long|unsigned long long int|float|double|std::(?:u?int(?:8|16|32|64)_t)|(?:u?int(?:8|16|32|64)_t)|std::size_t|size_t)$")


def text(source, node):
    return source[node.start_byte:node.end_byte].decode("utf-8", "surrogateescape")


def descendants(node):
    for child in node.named_children:
        yield child
        yield from descendants(child)


def parse_function(source, node, path, noreturn=()):
    body = node.child_by_field_name("body")
    dec = node.child_by_field_name("declarator")
    ty = node.child_by_field_name("type")
    if node.has_error or body is None or body.type != "compound_statement" or dec is None:
        return None, "invalid-or-function-try-block"
    functions = [x for x in [dec, *descendants(dec)] if x.type == "function_declarator"]
    cast = next((x for x in [dec,*descendants(dec)] if x.type=="operator_cast"),None)
    if not functions and cast is None: return None, "unsupported-declarator"
    fn = functions[0] if functions else cast.child_by_field_name("declarator")
    if fn is None:return None,"unsupported-declarator"
    named = fn.child_by_field_name("declarator") if functions else dec
    params = fn.child_by_field_name("parameters")
    if named is None or params is None: return None, "missing-name-or-parameters"
    name = text(source, named).strip() if functions else source[dec.start_byte:fn.start_byte].decode().strip()
    if not functions:ty=cast.child_by_field_name("type")
    if not name: return None, "unnamed"
    if any(x.type in ("co_return_statement", "co_await_expression", "co_yield_expression") for x in descendants(body)):
        return None, "coroutine-lifetime"
    prefix = source[node.start_byte:body.start_byte].decode("utf-8", "surrogateescape")
    if re.search(r"\b(?:consteval|naked)\b", prefix): return None, "consteval-or-naked"
    if "#" in prefix: return None, "preprocessor-in-signature"
    scopes = []
    parent = node.parent
    while parent is not None:
        if parent.type in ("namespace_definition", "class_specifier", "struct_specifier", "union_specifier"):
            scope = parent.child_by_field_name("name")
            if scope is None: scopes.append("(anonymous)")
            else: scopes.append(text(source, scope))
        parent = parent.parent
    scopes.reverse()
    parameters, signature_parts = [], []
    for index, p in enumerate(params.named_children):
        if p.type=="comment":continue
        index=len(parameters)
        decl = p.child_by_field_name("declarator")
        ptype = p.child_by_field_name("type")
        raw = text(source, p)
        # Remove the declared identifier by AST span, including pointer and
        # reference declarators; do not delete names from nested type syntax.
        name_node = decl
        while name_node is not None and name_node.type != "identifier":
            child = name_node.child_by_field_name("declarator")
            if child is None and name_node.type in ("reference_declarator","pointer_declarator","parenthesized_declarator") and name_node.named_children:
                child = name_node.named_children[-1]
            name_node = child
        signature_bytes = source[p.start_byte:p.end_byte]
        if name_node is not None:
            first = name_node.start_byte-p.start_byte; last = name_node.end_byte-p.start_byte
            signature_bytes = signature_bytes[:first]+signature_bytes[last:]
        signature = signature_bytes.decode("utf-8", "surrogateescape")
        signature = signature.split("=", 1)[0]
        argname = text(source, decl) if decl is not None and decl.type == "identifier" else ""
        signature_parts.append(re.sub(r"\s*([*&<>,:])\s*",r"\1"," ".join(signature.split())))
        typename = " ".join(text(source, ptype).split()) if ptype is not None else ""
        eligible = bool(argname and SCALAR.fullmatch(typename) and "const" not in signature and "volatile" not in signature
                        and "&" not in signature and "*" not in signature and "[" not in signature)
        parameters.append({"index": index, "name": argname, "type": typename, "abi":signature_parts[-1], "transform": eligible})
    ret = " ".join(text(source, ty).split()) if ty is not None else ""
    indirect_return = dec.type in ("pointer_declarator", "reference_declarator")
    numeric = bool(SCALAR.fullmatch(ret) and not indirect_return)
    returns = []
    def find_returns(n):
        for c in n.named_children:
            if c.type in ("lambda_expression", "function_definition", "class_specifier", "struct_specifier"):
                continue
            if c.type == "return_statement": returns.append(c)
            else: find_returns(c)
    find_returns(body)
    # Direct macro/preprocessor cases and braced returns remain observation-only.
    if any(x.type.startswith("preproc_") for x in descendants(body)) or any(
            not r.named_children or r.named_children[0].type == "initializer_list" for r in returns): numeric = False
    void = ret == "void" and not indirect_return and not any(x.type.startswith("preproc_") for x in descendants(body))
    if "noreturn" in prefix or name.rsplit("::",1)[-1] in noreturn:
        numeric = void = False
    signature = "::".join([*scopes, name]) + "(" + ",".join(signature_parts) + ")" + re.sub(r"\s+", " ", text(source, fn)[text(source, fn).rfind(")")+1:].strip())
    if indirect_return:
        ret += re.sub(r"\s+","",source[dec.start_byte:fn.start_byte].decode("utf-8","surrogateescape"))
    identity = path + "::" + signature + "->" + ret
    ident = hashlib.sha256(identity.encode("utf-8", "surrogateescape")).hexdigest()[:16]
    return {"id": ident, "autoId": ident, "signature": signature,
            "source": path, "line": node.start_point.row+1,
            "parameters": parameters, "return": ret or "constructor/destructor", "replace": numeric or void,
            "resultTransform": numeric, "_body": body, "_returns": returns, "_numeric": numeric, "_void": void}, None


def weave(source, path, aliases=None, noreturn=(), *, semantic=None, frames=None, inspect_skip=None):
    aliases = aliases or {}
    tree = PARSER.parse(source)
    edits, catalog, skipped, insertion = [], [], [], None
    if frames:
        edits.extend(frames.classes(tree.root_node))
    proofs = {}
    if semantic is not None:
        if semantic.get("source")!=path or semantic.get("sourceHash")!=hashlib.sha256(source).hexdigest():
            raise ValueError("Stale Clang evidence for "+path)
        proofs = dict(semantic["bindings"])
    enclosing = {}
    for node in descendants(tree.root_node):
        if node.type != "function_definition": continue
        if any(a.type in ("default_method_clause","delete_method_clause") for a in node.named_children):
            skipped.append({"line":node.start_point.row+1,"reason":"compiler-generated-or-deleted"}); continue
        outer=next((a for a in parents(node) if a.type in ("function_definition","lambda_expression")),None)
        if outer is not None and outer not in enclosing:
            item, reason = None, "unstable-enclosing-scope"
        else:
            item, reason = parse_function(source, node, path, noreturn)
        proof = None
        if item is None:
            if inspect_skip is not None:
                inspect_skip(node,reason)
            proof=proofs.pop(str(node.start_byte),None)
            if proof is None:
                skipped.append({"line": node.start_point.row+1, "reason": reason}); continue
            if proof["reason"]!=reason:
                raise ValueError("Clang evidence disagrees with the parser")
            if proof["status"]=="not-function":
                continue
            item = supplement(source,node,path,noreturn,proof)
        if not proof and outer is not None:
            bases=[text(source,b) for a in parents(node) if a.type in ("class_specifier","struct_specifier")
                   for b in a.named_children if b.type=="base_class_clause"]
            item["signature"]=enclosing[outer]+"::local"+"".join("".join(b.split()) for b in bases)+"::"+item["signature"]
            identity = path + "::" + item["signature"] + "->" + item["return"]
            item["autoId"]=hashlib.sha256(identity.encode()).hexdigest()[:16]
        # Preserve the original parse and identity of every descendant.
        # A repaired parent cannot turn an unaudited child into a regular row.
        if not proof:
            enclosing[node]=item["signature"]
        top=node
        while top.parent is not None and top.parent.type!="translation_unit": top=top.parent
        if insertion is None or top.start_byte<insertion.start_byte: insertion=top
        item["id"] = aliases.get(item["autoId"], item["autoId"])
        ident, body = item["id"], item.pop("_body")
        returns, numeric, void = item.pop("_returns"), item.pop("_numeric"), item.pop("_void")
        if hasattr(frames,"db") and item["signature"].startswith("catch("):
            item["retired"]="exception-handler"
            catalog.append(item)
            continue
        var = "pal4_weave_"+ident
        statements = [f"::pal4::mods::weave::Frame {var}{{0x{ident}ULL}};"]
        transforms = [f"{var}.argument({p['index']}u,{p['name']});" for p in item["parameters"] if p["transform"]]
        if transforms: statements.append("if("+var+"){"+"".join(transforms)+"}")
        if numeric:
            ret=item["return"]
            statements.append(f"if({var}){{{ret} {var}_value{{}};if({var}.replace({var}_value))return {var}.result({var}_value);}}")
            for r in returns:
                expr=r.named_children[0]
                edits.append((expr.start_byte, (var+".result<"+item["return"]+">(").encode()))
                edits.append((expr.end_byte, b")"))
        elif void:
            statements.append(f"if({var} && {var}.replaceVoid()){{{var}.resultVoid();return;}}")
        if frames and (not proof or (hasattr(frames,"db") and body and
                        proof["bodies"]==[body.start_byte] and proof["close"]==body.end_byte-1)):
            opening, ending = frames.wrap(node,item,body)
            statements.insert(0,opening)
            edits.append((body.end_byte-1,ending.encode()))
        elif proof and hasattr(frames,"life") and len(proof["bodies"])==1:
            statements.insert(0,frames.life(item,proof["bodies"][0]))
        for offset in proof["bodies"] if proof else [body.start_byte]:
            edits.append((offset+1, "".join(statements).encode()))
        catalog.append(item)
    if proofs:
        raise ValueError("Unused Clang evidence for "+path)
    if insertion is not None:
        include=('\n#include "core/mods/weave.h"\n#line '+str(insertion.start_point.row+1)+' '+json.dumps(path,ensure_ascii=True)+'\n').encode()
        edits.append((insertion.start_byte,include))
    for position, data in sorted(edits, key=lambda item:item[0], reverse=True):
        source=source[:position]+data+source[position:]
    return source, catalog, skipped


def supplement(source,node,path,noreturn,proof):
    """Reuse the v1 emitter. Only trust scalar spelling, never C++ fragments
    supplied by a report. Body edits and typed returns have different gates."""
    if proof["status"]!="definition" or not proof["bodies"]:
        raise ValueError("Incomplete Clang evidence")
    for offset in proof["bodies"]:
        if not node.start_byte<=offset<node.end_byte or source[offset:offset+1]!=b"{":
            raise ValueError("Clang body is not a literal brace in this definition")
    body=node.child_by_field_name("body")
    start=proof["start"]
    prefix=source[start:min(proof["bodies"])]
    if start<0 or re.search(rb"\b(?:consteval|naked)\b",prefix):
        raise ValueError("Unsupported supplemental definition")
    ordinary,_=parse_function(source,node,path,noreturn)
    parameters=[]
    for index,(name,ty,offset) in enumerate(proof["parameters"]):
        simple=bool(index<64 and re.fullmatch(r"[A-Za-z_]\w*",name,re.ASCII) and SCALAR.fullmatch(ty)
                    and start<=offset<min(proof["bodies"]) and source[offset:offset+len(name)]==name.encode())
        parameters.append(dict(index=index,name=name,type=ty,abi=ty,transform=simple))
    ret=proof["result"]
    # An unresolved preprocessor edge, function-try-block or recovery subtree
    # is *not* permission to rewrite return expressions. Keep these observable.
    numeric=void=False
    returns=[]
    if ordinary and proof["bodies"]==[body.start_byte] and proof["close"]==body.end_byte-1:
        numeric=ordinary["_numeric"] and ordinary["return"]==ret and bool(SCALAR.fullmatch(ret))
        void=ordinary["_void"] and ret=="void"
        returns=ordinary["_returns"]
    if proof["name"] in noreturn or b"noreturn" in prefix:
        numeric=void=False
    signature=proof["signature"]
    ident=hashlib.sha256((path+"::"+signature+"->"+ret).encode()).hexdigest()[:16]
    return dict(id=ident,autoId=ident,signature=signature,source=path,line=proof["line"],
                parameters=parameters,**{"return":ret or "constructor/destructor"},
                replace=numeric or void,resultTransform=numeric,semantic="clang-v1",
                _body=body,_returns=returns,_numeric=numeric,_void=void)


def parents(node):
    node=node.parent
    while node is not None:
        yield node
        node=node.parent
