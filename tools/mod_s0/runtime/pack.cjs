// Build-side only. Instrument selected source forms *before* either optimizer.
"use strict";
const ts = require("typescript");
const {minify} = require("terser");
const fs = require("node:fs");
const path = require("node:path");
const crypto = require("node:crypto");
const {execFileSync} = require("node:child_process");
const {strict: assert} = require("node:assert");
const [, , output, clang] = process.argv;
if (!output || !clang) throw Error("usage: node pack.cjs OUTPUT_DIR PATH_TO_CLANG");
const dir = path.resolve(output);
fs.mkdirSync(dir, {recursive: true});
process.chdir(__dirname);
const catalog = [];

function instrumentTS(context) {
    const f = context.factory;
    const visit = node => {
        // Only the unary number -> number declarations in this fixture are targets.
        if (ts.isFunctionDeclaration(node) && node.name && node.body &&
            node.parameters.length === 1 && node.type?.kind === ts.SyntaxKind.NumberKeyword) {
            assert(ts.isIdentifier(node.parameters[0].name));
            const source = node.getSourceFile();
            const id = catalog.length + 1;
            const line = source.getLineAndCharacterOfPosition(node.name.getStart()).line + 1;
            catalog.push({id, source: "rules.ts", line, name: node.name.text});
            const wrap = child => {
                if (ts.isFunctionLike(child)) throw Error("nested target inside a target not supported");
                if (ts.isReturnStatement(child) && child.expression) {
                    return f.updateReturnStatement(child, f.createCallExpression(
                        f.createIdentifier("onTsReturn"), undefined,
                        [f.createNumericLiteral(id), node.parameters[0].name, child.expression]));
                }
                return ts.visitEachChild(child, wrap, context);
            };
            return ts.visitEachChild(node, wrap, context);
        }
        return ts.visitEachChild(node, visit, context);
    };
    return file => file.fileName.endsWith("rules.ts") ? ts.visitNode(file, visit) : file;
}

async function buildTS() {
    const program = ts.createProgram(["rules.ts", "probe.ts"], {
        strict: true, skipLibCheck: true, noEmitOnError: true, types: [],
        target: ts.ScriptTarget.ES2020, module: ts.ModuleKind.None,
        outFile: "probe.js", lib: ["lib.es2020.d.ts"]
    });
    let js = "";
    const emit = program.emit(undefined, (_, content) => js = content,
        undefined, false, {before: [instrumentTS]});
    if (emit.emitSkipped || emit.diagnostics.length) {
        throw Error(ts.formatDiagnostics(emit.diagnostics, {
            getCanonicalFileName: s => s, getCurrentDirectory: process.cwd,
            getNewLine: () => "\n"
        }));
    }
    // Keep externally reached names; optimize the JS author code, not just emitted TS.
    const result = await minify(js, {compress: {passes: 2}, mangle: true, ecma: 2020});
    assert(result.code);
    return result.code;
}

function buildWasm(dest) {
    const code = fs.readFileSync("rules.c");
    const flags = ["--target=wasm32", "-nostdlib", "-std=c11"];
    const ast = JSON.parse(execFileSync(clang, [...flags, "-fsyntax-only",
        "-Xclang", "-ast-dump=json", "rules.c"], {encoding: "utf8"}));
    // Clang offsets are bytes, not UTF-16 indices. No regex-based call-site patching.
    const inserts = [];
    for (const fn of ast.inner.filter(n => n.kind === "FunctionDecl" && n.storageClass === "static")) {
        assert.equal(fn.type.qualType, "int (int)");
        const arg = fn.inner.find(x => x.kind === "ParmVarDecl").name;
        const body = fn.inner.find(x => x.kind === "CompoundStmt");
        assert.equal(body.inner.length, 1);
        const ret = body.inner[0];
        assert.equal(ret.kind, "ReturnStmt");
        const id = 101 + inserts.length / 2;
        catalog.push({id, source: "rules.c", line: fn.loc.line, name: fn.name});
        const {begin, end} = ret.inner[0].range;
        inserts.push([begin.offset, "s0_after(" + id + ", " + arg + ", ("],
                     [end.offset + end.tokLen, "))"]);
    }
    let woven = code;
    for (const [offset, text] of inserts.sort((a,b) => b[0] - a[0])) {
        woven = Buffer.concat([woven.subarray(0,offset), Buffer.from(text), woven.subarray(offset)]);
    }
    const input = path.join(dest, "woven.c");
    const wasm = path.join(dest, "rules.wasm");
    const bridge = '__attribute__((import_module("s0"),import_name("after"))) int s0_after(int,int,int);\n';
    fs.writeFileSync(input, Buffer.concat([Buffer.from(bridge), woven]));
    execFileSync(clang, [...flags, "-O3", "-flto", "-Wl,--no-entry", "-Wl,--strip-all",
        "-Wl,--export=dispatch", "-Wl,--export=ts_hook", "-Wl,--threads=1", input, "-o", wasm]);
    const bytes = fs.readFileSync(wasm);
    const module = new WebAssembly.Module(bytes);
    assert.deepEqual(WebAssembly.Module.exports(module).filter(e => e.kind === "function")
        .map(e => e.name).sort(), ["dispatch", "ts_hook"]);
    assert.deepEqual(WebAssembly.Module.imports(module),
        [{module: "s0", name: "after", kind: "function"}]);
    return bytes;
}

async function pack(sourceDir, dest) {
    catalog.length = 0;
    process.chdir(sourceDir);
    const js = await buildTS();
    const wasm = buildWasm(dest);
    assert.deepEqual(catalog.map(p => p.name), ["defend", "sum", "captured", "armor", "chain"]);
    const header = Buffer.alloc(8);
    header.write("P4S0");
    header.writeUInt32LE(wasm.length, 4);
    const script = Buffer.from("const catalog = " + JSON.stringify(catalog) + ";\n" + js);
    const bundle = Buffer.concat([header, wasm, script]);
    fs.writeFileSync(path.join(dest, "rules.p4s0"), bundle);
    console.log(JSON.stringify({variant: path.basename(dest), sha256: crypto.createHash("sha256").update(bundle).digest("hex"),
        bytes: bundle.length, targets: catalog, typescript: ts.version}));
}

async function buildPair() {
    // Build two real author revisions without ever modifying the working tree.
    const edited = path.join(dir, "edited");
    assert.notEqual(edited, __dirname);
    fs.mkdirSync(edited, {recursive: true});
    for (const file of ["rules.ts", "rules.c", "probe.ts"]) {
        const source = fs.readFileSync(path.join(__dirname, file), "utf8");
        const changed = file === "rules.ts" ? source.replace("value - 2;", "value - 4;")
                      : file === "rules.c" ? source.replace("value - 3;", "value - 5;") : source;
        if (file !== "probe.ts") assert.notEqual(source, changed);
        fs.writeFileSync(path.join(edited, file), changed);
    }
    await pack(__dirname, dir);
    await pack(edited, edited);
}
buildPair().catch(error => { console.error(error); process.exitCode = 1; });
