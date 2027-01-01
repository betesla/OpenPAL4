"use strict";
// Author-side compiler. The loader and archive validation are separate.
const fs = require("node:fs");
const path = require("node:path");
const crypto = require("node:crypto");
let pkg = "", field = "";
function fail(code, message, details = []) {
    process.stderr.write(JSON.stringify({code, package: pkg, field, message, details}) + "\n");
    process.exitCode = 1;
}
try {
    const ts = require("typescript");
    const [projectArg, stageArg, ...extra] = process.argv.slice(2);
    if (!projectArg || !stageArg || (extra.length && (extra.length!==2 || !["--host","--reference-host"].includes(extra[0]))))
        throw new Error("usage: node compile.cjs PROJECT NEW_STAGE [--host HOST]");
    const reference=extra.length?require("./capability_sdk.cjs").generate(extra[1]):null;
    const sdk=extra[0]==="--host"?reference:{dts:"",header:""};
    const project = path.resolve(projectArg), stage = path.resolve(stageArg);
    if (fs.existsSync(stage)) throw new Error("stage must not exist");
    const manifest = JSON.parse(fs.readFileSync(path.join(project, "mod.json"), "utf8"));
    pkg = manifest.id;
    if (typeof pkg !== "string" || !/^[a-z0-9][a-z0-9._-]*$/.test(pkg)) throw new Error("invalid package id");
    const settings = manifest.settings ?? {};
    if (!settings || typeof settings !== "object" || Array.isArray(settings)) throw new Error("settings must be an object");
    const settingKeys = Object.keys(settings).sort();
    const types = {int: "number", bool: "boolean", string: "string"};
    for (const key of settingKeys) {
        if (!key || !settings[key] || !Object.hasOwn(types, settings[key].type)) throw new Error(`invalid setting: ${key}`);
    }
    const interfaces = [];
    for (const group of [manifest.requires, manifest.optional]) {
        if (group == null) continue;
        if (typeof group !== "object" || Array.isArray(group)) throw new Error("interface group must be an object");
        const entries = group.interfaces ?? {};
        if (!entries || typeof entries !== "object" || Array.isArray(entries)) throw new Error("interfaces must be an object");
        for (const key of Object.keys(entries)) {
            if (!key || typeof entries[key] !== "string") throw new Error("invalid interface declaration");
            interfaces.push(key);
        }
    }
    const ifaceType = [...new Set(interfaces)].sort().map(JSON.stringify).join(" | ") || "never";
    const settingType = settingKeys.map(JSON.stringify).join(" | ") || "never";
    // Single interface description drives the TypeScript and C declarations.
    const api = [
        {name:"modFrame<T=unknown>",ts:"token: number, request: object",result:"T",c:"int32_t pal4_frame(int32_t token, const char* request, int32_t length, char* response, int32_t capacity)",import:"frame"},
        {name:"modAfter", ts:"key: string, value: number", result:"number", c:"int32_t pal4_after(int32_t function_index, int32_t value)", import:"after"},
        {name:"modInvoke", ts:"key: string, value: number, body: (value: number) => number", result:"number", c:"int32_t pal4_invoke(int32_t function_index, int32_t value)", import:"invoke"},
        {name:"modNext", ts:"value: number", result:"number", c:"int32_t pal4_next(int32_t value)", import:"next"},
        {name:"modWasm", ts:"name: string, value: number", result:"number"},
        {name:"modService", ts:`api: ${ifaceType}, name: string, value: number, provider?: string`, result:"number"},
        ...settingKeys.map(k => ({name:"modSetting", ts:`name: ${JSON.stringify(k)}`, result:types[settings[k].type]}))
    ];
    const settingDeclarations = settingKeys.length ? "" : "declare function modSetting(name: never): never;\n";
    const dts = sdk.dts + `// Generated from the PAL4 author interface.\ntype Pal4SettingName = ${settingType};\n` +
        api.map(a => `declare function ${a.name}(${a.ts}): ${a.result};\n`).join("") + settingDeclarations +
        `declare const host: { readonly objects: <T=any>(request: object) => T; readonly services: <T=any>(request: object) => T; };\n`;
    for (const name of ["objects","services"]) {
        api.push({c:`int32_t pal4_${name}(const char* request, int32_t length, char* response, int32_t capacity)`,import:name});
    }
    const catalog = [];
    let js = "", map = "";
    if (manifest.entry != null) {
        field = "entry";
        const entry = manifest.entry;
        if (typeof entry !== "string" || !/^src\/(?:[A-Za-z0-9_.-]+\/)*[A-Za-z0-9_.-]+\.ts$/.test(entry) || entry.split("/").includes(".."))
            throw new Error("entry must be a relative src/*.ts path");
        const entryPath = path.resolve(project, entry);
        const realRoot = fs.realpathSync(project), realEntry = fs.realpathSync(entryPath);
        if (!realEntry.startsWith(realRoot + path.sep)) throw new Error("entry escapes project");
        const text = fs.readFileSync(realEntry, "utf8");
        const opts = {strict: true, noEmitOnError: true, types: [], target: ts.ScriptTarget.ES2020,
            module: ts.ModuleKind.None, sourceMap: true, inlineSources: true, newLine: ts.NewLineKind.LineFeed,
            outFile: path.join(stage, "dist", "main.js"), lib: ["lib.es2020.d.ts"], noResolve: true};
        const declarationPath = path.join(project, "__pal4_generated__.d.ts");
        // Variable-bound arrows need their lexical parent before type checking.
        const host = ts.createCompilerHost(opts, true);
        const originalRead = host.readFile.bind(host), originalExists = host.fileExists.bind(host);
        host.readFile = p => path.resolve(p) === declarationPath ? dts : originalRead(p);
        host.fileExists = p => path.resolve(p) === declarationPath || originalExists(p);
        const program = ts.createProgram([realEntry, declarationPath], opts, host);
        const src = program.getSourceFile(realEntry);
        if (!src) throw new Error("entry source unavailable");
        if (src.referencedFiles.length || src.typeReferenceDirectives.length || src.libReferenceDirectives.length)
            throw new Error("triple-slash references are not supported");
        if (ts.isExternalModule(src)) throw new Error("entry must be a global script, not a module");
        const isNum = t => t && t.kind === ts.SyntaxKind.NumberKeyword;
        const init = src.statements.find(n => ts.isFunctionDeclaration(n) && n.name?.text === "init" && n.body && n.parameters.length === 0 && isNum(n.type));
        if (!init) throw new Error("entry requires top-level function init(): number");
        const printer = ts.createPrinter({removeComments: true, newLine: ts.NewLineKind.LineFeed});
        const seen = new Set();
        const labels = new WeakMap();
        function scan(node, scopes) {
            if (ts.isClassDeclaration(node) || ts.isClassExpression(node) || ts.isModuleDeclaration(node) ||
                ts.isImportDeclaration(node) || ts.isImportEqualsDeclaration(node) || ts.isExportDeclaration(node) ||
                (ts.isCallExpression(node) && node.expression.kind === ts.SyntaxKind.ImportKeyword))
                throw new Error(`unsupported syntax: ${ts.SyntaxKind[node.kind]}`);
            if (ts.isFunctionDeclaration(node) && !node.body)
                throw new Error("function overloads or ambient declarations are not supported");
            if (ts.isFunctionLike(node) && node.body) {
                if (!(ts.isFunctionDeclaration(node) || ts.isFunctionExpression(node) || ts.isArrowFunction(node)) ||
                    node.asteriskToken || node.modifiers?.some(m => m.kind === ts.SyntaxKind.AsyncKeyword))
                    throw new Error(`unsupported function syntax: ${ts.SyntaxKind[node.kind]}`);
                let name = node.name && ts.isIdentifier(node.name) ? node.name.text : undefined;
                if (!name && (ts.isArrowFunction(node) || ts.isFunctionExpression(node)) && ts.isVariableDeclaration(node.parent) && ts.isIdentifier(node.parent.name)) name = node.parent.name.text;
                const eligible = node.parameters.length === 1 && isNum(node.parameters[0].type) && isNum(node.type);
                if (eligible && !name) throw new Error("anonymous numeric function requires a named variable binding");
                if (eligible && !ts.isIdentifier(node.parameters[0].name)) throw new Error("numeric function argument must be an identifier");
                if (eligible && (node.parameters[0].initializer || node.parameters[0].dotDotDotToken || node.parameters[0].questionToken))
                    throw new Error("numeric function argument cannot be optional, defaulted or rest");
                if (name && eligible) {
                    const full = [...scopes, name].join(".");
                    let anchor = node;
                    if ((ts.isArrowFunction(node) || ts.isFunctionExpression(node)) && ts.isVariableDeclaration(node.parent)) {
                        anchor = node.parent.parent.parent;
                    }
                    const start = src.getLineAndCharacterOfPosition(anchor.getStart(src)).line;
                    const lines = text.split(/\r?\n/);
                    const kind = start > 0 && /^\s*\/\/\s*@pal4-f32\s*$/.test(lines[start - 1]) ? "f32" : "i32";
                    const key = `${pkg}/${entry.slice(4, -3)}::${full}(${kind})->${kind}`;
                    if (seen.has(key)) throw new Error(`duplicate function key: ${key}`);
                    seen.add(key);
                    const line = src.getLineAndCharacterOfPosition(node.getStart(src)).line + 1;
                    const canonical = printer.printNode(ts.EmitHint.Unspecified, node, src).replace(/\r\n/g, "\n").trim();
                    catalog.push({key, name: full, fingerprint: crypto.createHash("sha256").update(canonical).digest("hex"), source: entry, line, language: "ts"});
                    labels.set(node, key);
                }
                const next = name ? [...scopes, name] : scopes;
                ts.forEachChild(node, child => scan(child, next));
                return;
            }
            ts.forEachChild(node, child => scan(child, scopes));
        }
        scan(src, []);
        const diagnostics = ts.getPreEmitDiagnostics(program);
        if (diagnostics.length) {
            const error = new Error("TypeScript diagnostics");
            error.diagnostics = diagnostics.map(d => ({code: d.code, message: ts.flattenDiagnosticMessageText(d.messageText, "\n"),
                source: d.file && path.resolve(d.file.fileName) === realEntry ? entry : undefined,
                line: d.file && d.start != null ? d.file.getLineAndCharacterOfPosition(d.start).line + 1 : undefined}));
            throw error;
        }
        const transformer = context => {
            const f = context.factory;
            function visit(node) {
                const key = labels.get(node);
                if (key) {
                    const argument = node.parameters[0].name;
                    const original = ts.visitNode(node.body, visit);
                    const inner = f.createArrowFunction(undefined, undefined,
                        [f.createParameterDeclaration(undefined, undefined, argument, undefined, undefined, undefined)],
                        undefined, f.createToken(ts.SyntaxKind.EqualsGreaterThanToken), original);
                    const invoke = f.createCallExpression(f.createIdentifier("modInvoke"), undefined,
                        [f.createStringLiteral(key), argument, inner]);
                    const body = f.createBlock([f.createReturnStatement(invoke)], true);
                    if (ts.isFunctionDeclaration(node)) return f.updateFunctionDeclaration(node,node.modifiers,node.asteriskToken,node.name,node.typeParameters,node.parameters,node.type,body);
                    if (ts.isFunctionExpression(node)) return f.updateFunctionExpression(node,node.modifiers,node.asteriskToken,node.name,node.typeParameters,node.parameters,node.type,body);
                    if (ts.isArrowFunction(node)) return f.updateArrowFunction(node,node.modifiers,node.typeParameters,node.parameters,node.type,node.equalsGreaterThanToken,body);
                    throw new Error("unsupported function form");
                }
                return ts.visitEachChild(node, visit, context);
            }
            return file => ts.visitNode(file, visit);
        };
        const result = program.emit(undefined, (filename, content) => { if (filename.endsWith(".js.map")) map = content; else if (filename.endsWith(".js")) js = content; }, undefined, false, {before: [transformer]});
        if (result.emitSkipped || !js || !map) throw new Error("TypeScript emit failed");
        const sourceMap = JSON.parse(map);
        sourceMap.sources = ["../" + entry]; sourceMap.sourcesContent = [text]; sourceMap.sourceRoot = ""; sourceMap.file = "main.js";
        map = JSON.stringify(sourceMap);
    }
    const cImports = api.filter(a => a.c).map(a => `#if defined(__wasm__)\n__attribute__((import_module("pal4"), import_name("${a.import}")))\n#endif\n${a.c};`).join("\n");
    const header = `/* Generated PAL4 Wasm import; index is one-based functions.json order. */\n#ifndef PAL4_SDK_H\n#define PAL4_SDK_H\n#include <stdint.h>\n${cImports}\n${sdk.header}${catalog.map((f, i) => `#define PAL4_FUNCTION_${i + 1} ${i + 1} /* ${f.key} */`).join("\n")}\n#endif\n`;
    fs.mkdirSync(stage, {recursive: false});
    fs.mkdirSync(path.join(stage, "sdk"));
    fs.writeFileSync(path.join(stage, "sdk", "pal4.d.ts"), dts);
    fs.writeFileSync(path.join(stage, "sdk", "pal4.h"), header);
    if(reference){
        fs.writeFileSync(path.join(stage,"sdk","capabilities.json"),reference.catalog);
        // Exporting editor hints must not rewrite a pre-capability package or
        // affect its C guest, even after wasm.py appends private continuations.
        if(reference!==sdk){
            fs.writeFileSync(path.join(stage,"reference.d.ts"),reference.dts);
            fs.writeFileSync(path.join(stage,"reference.h"),reference.header);
        }
    }
    fs.writeFileSync(path.join(stage, "functions.json"), JSON.stringify(catalog, null, 2) + "\n");
    if (manifest.entry != null) {
        fs.mkdirSync(path.join(stage, "dist"));
        fs.writeFileSync(path.join(stage, "dist", "main.js"), js);
        fs.writeFileSync(path.join(stage, "dist", "main.js.map"), map);
    }
} catch (error) {
    fail(error.diagnostics ? "TS_DIAGNOSTIC" : "COMPILER_ERROR", error.message, error.diagnostics || []);
}
