"""Compile a small, explicit C ABI. Weave private call sites before wasm32 optimization."""
import hashlib
import json
import subprocess


def _leaf_expression(node, parameter_id):
    """Allow only scalar integer expressions reproducible in a second VM."""
    kind = node["kind"]
    if node.get("type", {}).get("qualType") not in ("int", "unsigned int"):
        return False
    # Macro expansions need not denote the same expression in the generated body.
    if any("offset" not in pos for pos in node["range"].values()):
        return False
    if kind == "DeclRefExpr":
        return node["referencedDecl"]["id"] == parameter_id
    if kind == "IntegerLiteral":
        return True
    if kind == "BinaryOperator":
        if node["opcode"] not in ("+", "-", "*", "/", "%", "<<", ">>", "&", "^", "|",
                                   "==", "!=", "<", "<=", ">", ">=", "&&", "||"):
            return False
    elif kind == "UnaryOperator":
        if node["opcode"] not in ("+", "-", "~", "!"):
            return False
    elif kind not in ("ImplicitCastExpr", "CStyleCastExpr", "ParenExpr", "ConditionalOperator"):
        return False
    return all(_leaf_expression(child, parameter_id) for child in node["inner"])


def build(clang, source, mod_id, filename, stage, functions):
    flags = [clang, "--target=wasm32", "-std=c11", "-ffreestanding", "-nostdlib", "-Werror",
             "-I", str(stage / "sdk")]
    def run(args):
        proc = subprocess.run(flags + args, cwd=stage, timeout=45, capture_output=True)
        if proc.returncode:
            raise ValueError(proc.stderr.decode("utf-8", "replace"))
        return proc.stdout

    (stage / "input.c").write_bytes(source)
    ast = json.loads(run(["-include", "pal4.h", "-fsyntax-only", "-Xclang",
                          "-ast-dump=json", "input.c"]))
    edits, exports, macros, bodies = [], [], [], []
    for fn in ast["inner"]:
        if fn["kind"] != "FunctionDecl" or "includedFrom" in fn["loc"]:
            continue
        body = next((x for x in fn.get("inner", []) if x["kind"] == "CompoundStmt"), None)
        if not body:
            continue
        name = fn["name"]
        if name.startswith("__pal4_body_"):
            raise ValueError("Reserved Wasm continuation export: " + name)
        if fn.get("storageClass") != "static":
            exports.append("-Wl,--export=" + name)
            continue
        if fn["type"]["qualType"] != "int (int)" or len(body.get("inner", [])) != 1:
            raise ValueError(f"Unsupported internal function {name}: expected int(int) with one return")
        ret = body["inner"][0]
        if ret["kind"] != "ReturnStmt":
            raise ValueError("A private numerical function must return one expression")
        params = [n for n in fn["inner"] if n["kind"] == "ParmVarDecl"]
        if (len(params) != 1 or not params[0].get("name") or
                any("offset" not in pos for pos in (*fn["range"].values(), *body["range"].values())) or
                not _leaf_expression(ret["inner"][0], params[0]["id"])):
            raise ValueError(f"Unsupported internal function {name}: expected a pure integer "
                             "expression using only the parameter and literals")
        arg = params[0]["name"]
        first = fn["range"]["begin"]["offset"]
        last = fn["range"]["end"]["offset"] + fn["range"]["end"]["tokLen"]
        functions.append(dict(key=f"{mod_id}/{filename[4:-2]}::{name}(i32)->i32", name=name,
                              fingerprint=hashlib.sha256(source[first:last]).hexdigest(),
                              source=filename,
                              line=1+source[:fn["loc"]["offset"]].count(b"\n"), language="wasm"))
        # Dispatch before evaluating the expression. Around can supply a new
        # argument to next, and Replace can skip the body entirely.
        macro = f"PAL4_WASM_{name}"
        macros.append(f"#define {macro} {len(functions)}\n")
        symbol = f"__pal4_body_{len(functions)}"
        bodies.append("-Wl,--export=" + symbol)
        begin = body["range"]["begin"]["offset"]
        replacement = (f"{{ return pal4_invoke({macro}, {arg}); }}\n"
                       f"int {symbol}(int {arg}) ").encode()
        edits.append((begin, replacement))
    if not exports:
        raise ValueError("No public Wasm functions")
    header = stage / "sdk/pal4.h"
    header.write_bytes(header.read_bytes().rstrip().removesuffix(b"#endif")
                       + "".join(macros).encode() + b"#endif\n")
    for pos, text in sorted(edits, reverse=True):
        source = source[:pos] + text + source[pos:]
    (stage / "woven.c").write_bytes(b'#include "pal4.h"\n' + source)
    run(["-O3", "-flto", "-Wl,--strip-all", "-Wl,--no-entry", "-Wl,--threads=1",
         *exports, *bodies, "woven.c", "-o", "module.wasm"])
    return (stage / "module.wasm").read_bytes()
