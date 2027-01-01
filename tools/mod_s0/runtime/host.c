// Standalone S0 experiment. This host only consumes the locally generated fixture.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <quickjs.h>
#include <wasm3.h>

// Each generation owns its guest state. Callbacks must resolve their own
// instance even while the candidate and the active guest coexist.
typedef struct {
    IM3Environment env;
    IM3Runtime vm;
    IM3Function dispatch, hook;
    JSRuntime *js;
    JSContext *ctx;
    uint8_t *buf;
    int inside_wasm;
} Guest;

static void release(Guest *g) {
    if (g->vm) m3_FreeRuntime(g->vm);
    if (g->env) m3_FreeEnvironment(g->env);
    if (g->ctx) JS_FreeContext(g->ctx);
    if (g->js) JS_FreeRuntime(g->js);
    free(g->buf);
    free(g);
}

static JSValue invoke(JSContext *context, JSValueConst self, int argc, JSValueConst *argv) {
    Guest *g = JS_GetContextOpaque(context);
    int32_t a, b, c, value;
    if (g->inside_wasm)
        return JS_ThrowInternalError(context, "wasm reentry");
    if (argc != 3 || JS_ToInt32(context, &a, argv[0]) ||
        JS_ToInt32(context, &b, argv[1]) || JS_ToInt32(context, &c, argv[2]))
        return JS_ThrowTypeError(context, "three i32 parameters required");
    IM3Function fn = a == 0 ? g->dispatch : g->hook;
    g->inside_wasm = 1;
    M3Result error = a == 0 ? m3_CallV(fn, b, c) : m3_CallV(fn, a, b, c);
    if (!error) error = m3_GetResultsV(fn, &value);
    g->inside_wasm = 0;
    if (error) return JS_ThrowInternalError(context, "%s", error);
    return JS_NewInt32(context, value);
}

// Guest internal function -> TS observer. No guest memory pointers cross the boundary.
m3ApiRawFunction(observe) {
    m3ApiReturnType(int32_t)
    m3ApiGetArg(int32_t, id)
    m3ApiGetArg(int32_t, input)
    m3ApiGetArg(int32_t, value)
    Guest *g = m3_GetUserData(runtime);
    JSContext *ctx = g->ctx;
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue fn = JS_GetPropertyStr(ctx, global, "onWasmReturn");
    JSValue args[] = {JS_NewInt32(ctx, id), JS_NewInt32(ctx, input), JS_NewInt32(ctx, value)};
    JSValue out = JS_Call(ctx, fn, JS_UNDEFINED, 3, args);
    JS_FreeValue(ctx, fn);
    JS_FreeValue(ctx, global);
    int32_t result;
    if (JS_IsException(out) || JS_ToInt32(ctx, &result, out)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, out);
        m3ApiTrap("TS observer rejected result");
    }
    JS_FreeValue(ctx, out);
    m3ApiReturn(result);
}

static int evaluate(Guest *g, const char *script, size_t length, int print_result) {
    JSValue out = JS_Eval(g->ctx, script, length, "s0.js", JS_EVAL_TYPE_GLOBAL);
    int error = JS_IsException(out);
    if (error) out = JS_GetException(g->ctx);
    if (error || print_result) {
        const char *text = JS_ToCString(g->ctx, out);
        if (text) {
            fprintf(error ? stderr : stdout, "%s\n", text);
            JS_FreeCString(g->ctx, text);
        } else {
            error = 1;
        }
    }
    JS_FreeValue(g->ctx, out);
    return error;
}

static const char *load(Guest *g, const char *path, int print_result) {
    FILE *f = fopen(path, "rb");
    if (!f) return "cannot open fixture";
    long size = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
    if (size < 17 || size > 1024*1024) {
        fclose(f);
        return "bad fixture size";
    }
    rewind(f);
    uint8_t *buf = g->buf = malloc((size_t)size + 1);
    size_t got = buf ? fread(buf, 1, size, f) : 0;
    fclose(f);
    if (got != (size_t)size) return "truncated fixture";
    buf[size] = 0;
    if (memcmp(buf, "P4S0", 4)) return "bad magic";
    uint32_t length = 0;
    for (int i = 0; i < 4; ++i) length |= (uint32_t)buf[4+i] << (i * 8);
    if (length < 8 || length >= (uint32_t)size - 8) return "bad wasm length";

    if (!(g->js = JS_NewRuntime())) return "cannot create JS runtime";
    JS_SetMemoryLimit(g->js, 16 * 1024 * 1024);
    if (!(g->ctx = JS_NewContext(g->js))) return "cannot create JS context";
    JS_SetContextOpaque(g->ctx, g);
    if (!(g->env = m3_NewEnvironment())) return "cannot create Wasm environment";
    if (!(g->vm = m3_NewRuntime(g->env, 64 * 1024, g))) return "cannot create Wasm runtime";
    IM3Module module = NULL;
    M3Result err = m3_ParseModule(g->env, &module, buf + 8, length);
    if (err) return err;
    if ((err = m3_LoadModule(g->vm, module))) {
        m3_FreeModule(module);
        return err;
    }
    if ((err = m3_LinkRawFunction(module, "s0", "after", "i(iii)", observe)) ||
        (err = m3_FindFunction(&g->dispatch, g->vm, "dispatch")) ||
        (err = m3_FindFunction(&g->hook, g->vm, "ts_hook"))) return err;

    JSValue global = JS_GetGlobalObject(g->ctx);
    JS_SetPropertyStr(g->ctx, global, "invokeWasm", JS_NewCFunction(g->ctx, invoke, "invokeWasm", 3));
    JS_FreeValue(g->ctx, global);
    if (evaluate(g, (char *)buf + 8 + length, size - 8 - length, print_result))
        return "guest initialization failed";
    global = JS_GetGlobalObject(g->ctx);
    JSValue entry = JS_GetPropertyStr(g->ctx, global, "pulse");
    int callable = JS_IsFunction(g->ctx, entry);
    JS_FreeValue(g->ctx, entry);
    JS_FreeValue(g->ctx, global);
    return callable ? NULL : "missing pulse";
}

int main(int argc, char **argv) {
    int swap = argc >= 3 && strcmp(argv[1], "--swap") == 0;
    if (!swap && argc != 2) {
        fprintf(stderr, "usage: s0-runtime FILE.p4s0 | --swap FILE.p4s0 ...\n");
        return 1;
    }
    Guest *active = NULL;
    int generation = 0;
    for (int i = swap ? 2 : 1; i < argc; ++i) {
        Guest *candidate = calloc(1, sizeof(Guest));
        const char *error = candidate ? load(candidate, argv[i], !swap) : "allocation failed";
        const int accepted = error == NULL;
        if (error) {
            fprintf(stderr, "S0: %s\n", error);
            if (candidate) release(candidate);
            if (!active) return 1;
        } else {
            // No outstanding calls in this test: this is a synchronous safe point.
            Guest *old = active;
            active = candidate;
            ++generation;
            if (old) release(old);
        }
        if (swap) {
            printf("%d %d ", generation, accepted);
            if (evaluate(active, "pulse()", strlen("pulse()"), 1)) {
                release(active);
                return 1;
            }
        }
    }
    release(active);
    return 0;
}
