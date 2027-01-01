#include "mods.h"
#include "guest_wasm.h"

#include <quickjs.h>
#include <wasm3.h>

#include <chrono>
#include <bit>
#include <cmath>
#include <cstring>
#include <exception>
#include <limits>
#include <utility>

namespace pal4::mods {
namespace {

struct Value {
    JSContext* ctx;
    JSValue value;
    Value(JSContext* context, JSValue v) : ctx(context), value(v) {}
    ~Value() { JS_FreeValue(ctx, value); }
    Value(const Value&) = delete;
    Value& operator=(const Value&) = delete;
};

struct Text {
    JSContext* ctx;
    size_t length{};
    const char* bytes;
    Text(JSContext* context, JSValueConst string)
        : ctx(context), bytes(JS_ToCStringLen(ctx, &length, string)) {}
    ~Text() { if (bytes) JS_FreeCString(ctx, bytes); }
    Text(const Text&) = delete;
    Text& operator=(const Text&) = delete;
};

// Do not execute a thrown object's toString/getter to produce a diagnostic:
// that could dispatch another service while unwinding the failed operation.
std::string exception_text(JSContext* ctx, JSValueConst error) {
    auto message = [ctx](JSValueConst v) -> std::string {
        if (JS_IsString(v)) {
            Text text(ctx, v);
            if (text.bytes) return {text.bytes, text.length};
        }
        return "JavaScript exception";
    };
    if (!JS_IsError(ctx, error)) return message(error);
    const auto atom = JS_NewAtom(ctx, "message");
    if (atom == JS_ATOM_NULL) return "JavaScript error";
    JSPropertyDescriptor desc{};
    const auto found = JS_GetOwnProperty(ctx, &desc, error, atom);
    JS_FreeAtom(ctx, atom);
    if (found <= 0) return "JavaScript error";
    Value value(ctx, desc.value), getter(ctx, desc.getter), setter(ctx, desc.setter);
    return message(value.value);
}

using Clock = std::chrono::steady_clock;

class Interpreters final : public Guest {
    const Package& package_;
    const std::string id_;
    Json settings_;
    After after_;
    const Next* next_{};
    bool next_fp_{};
    std::unique_ptr<Interpreters> leaves_;
    JSRuntime* js_{};
    JSContext* ctx_{};
    guest_detail::WasmInput input_; // wasm3 borrows these bytes until runtime destruction
    IM3Environment env_{};
    IM3Runtime wasm_{};
    std::exception_ptr pending_;
    Clock::time_point deadline_{};
    unsigned depth_{};
    bool timed_out_{}, inside_wasm_{}, started_{};

    // One deadline for nested entries, including callbacks into this guest.
    struct CallScope {
        Interpreters& guest;
        explicit CallScope(Interpreters& g) : guest(g) {
            if (g.depth_ >= 32) fail("GUEST_BUDGET", g.id_, "call", "guest call depth exceeded");
            if (!g.depth_) {
                g.deadline_ = Clock::now() + std::chrono::seconds(1);
                g.timed_out_ = false;
            }
            ++g.depth_;
        }
        ~CallScope() { --guest.depth_; }
    };

    static int interrupt(JSRuntime*, void* opaque) noexcept {
        auto& self = *static_cast<Interpreters*>(opaque);
        if (Clock::now() >= self.deadline_) self.timed_out_ = true;
        return self.timed_out_;
    }

    [[noreturn]] void reject(const std::string& field, const std::string& reason,
                             bool handler = false) const {
        fail(!started_ ? "GUEST_INIT" : handler ? "GUEST_HANDLER" : "GUEST_CALL", id_, field, reason);
    }

    // Preserve the original provider's diagnostics across both interpreter C ABIs.
    void check(const std::string& field) {
        if (pending_) {
            if (ctx_ && JS_HasException(ctx_)) JS_FreeValue(ctx_, JS_GetException(ctx_));
            std::rethrow_exception(std::exchange(pending_, {}));
        }
        if (timed_out_ || (ctx_ && Clock::now() >= deadline_)) {
            if (ctx_ && JS_HasException(ctx_)) JS_FreeValue(ctx_, JS_GetException(ctx_));
            fail("GUEST_BUDGET", id_, field, "JavaScript execution interrupted");
        }
        if (ctx_ && JS_HasException(ctx_)) {
            Value error(ctx_, JS_GetException(ctx_));
            const auto message = exception_text(ctx_, error.value);
            if (JS_HasException(ctx_)) JS_FreeValue(ctx_, JS_GetException(ctx_));
            reject(field, message);
        }
        if (ctx_ && JS_IsJobPending(js_)) reject(field, "asynchronous JavaScript is not supported");
    }

    int32_t integer(JSValueConst arg, const std::string& field) const {
        double number{};
        if (!JS_IsNumber(arg) || JS_ToFloat64(ctx_, &number, arg) || !std::isfinite(number) ||
            number != std::trunc(number) || number < std::numeric_limits<int32_t>::min() ||
            number > std::numeric_limits<int32_t>::max())
            reject(field, "expected a finite signed i32, without coercion");
        return static_cast<int32_t>(number);
    }

    std::string key(JSValueConst arg) const {
        if (!JS_IsString(arg)) reject("argument", "expected a string key");
        Text text(ctx_, arg);
        if (!text.bytes) reject("argument", "cannot read string key");
        std::string result(text.bytes, text.length);
        if (result.empty() || result.find('\0') != result.npos) reject("argument", "invalid key");
        return result;
    }

    JSValue setting(const std::string& name) const {
        auto found = settings_.find(name);
        if (found == settings_.end()) reject("settings." + name, "unknown setting");
        if (found->is_boolean()) return JS_NewBool(ctx_, found->get<bool>());
        if (found->is_string()) {
            const auto& s = found->get_ref<const std::string&>();
            return JS_NewStringLen(ctx_, s.data(), s.size());
        }
        if (found->is_number()) {
            const auto n = found->get<double>();
            if (std::isfinite(n) && (!found->is_number_integer() || std::abs(n) <= 9007199254740991.0))
                return JS_NewFloat64(ctx_, n);
        }
        reject("settings." + name, "unsupported or inexact setting value");
    }

    int32_t encode(JSValueConst value, const std::string& name, bool fp) const {
        if (!fp) return integer(value,name);
        double d{};
        if (!JS_IsNumber(value) || JS_ToFloat64(ctx_, &d, value) || !std::isfinite(d) ||
            std::abs(d) > std::numeric_limits<float>::max()) reject(name,"expected finite f32");
        return std::bit_cast<int32_t>(static_cast<float>(d));
    }
    JSValue decode(int32_t bits, bool fp) const {
        return fp ? JS_NewFloat64(ctx_,std::bit_cast<float>(bits)) : JS_NewInt32(ctx_,bits);
    }
    int32_t resume(int32_t bits) const {
        if (!next_ || !*next_) reject("next","next is only available inside Around");
        return (*next_)(bits);
    }
    std::string frame_request(int32_t token,std::string_view request){
        if(!frame || request.size()>65536)reject("frame","No current frame or request too large");
        auto response=frame(token,parse_json(request,"frame")).dump();
        if(response.size()>65536)reject("frame","Response too large");
        return response;
    }
    enum Bridge { AfterCall, WasmCall, Setting, Service, Invoke, Continue, FrameCall, Objects, Services };
    std::string request(int op, std::string_view bytes) {
        auto& endpoint = op == Objects ? objects : services;
        const auto* name = op == Objects ? "objects" : "services";
        if (!endpoint || bytes.empty() || bytes.size()>65536)
            reject(name,"Unbound callback or invalid request size");
        auto response=endpoint(parse_json(bytes,name)).dump();
        if (response.size()>65536) reject(name,"Response too large");
        return response;
    }
    static JSValue bridge(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv, int op) noexcept {
        auto& self = *static_cast<Interpreters*>(JS_GetContextOpaque(ctx));
        try {
            if (self.pending_) return JS_ThrowInternalError(ctx, "guest callback already failed");
            if (interrupt(self.js_, &self)) return JS_ThrowInternalError(ctx, "guest budget exhausted");
            const int expected = op == Service || op == Invoke ? 3 :
                op == Setting || op == Continue || op == Objects || op == Services ? 1 : 2;
            if (argc != expected && !(op == Service && argc == 4))
                self.reject("argument", "invalid bridge argument count");
            if(op==FrameCall || op==Objects || op==Services){
                Value wire(ctx,JS_JSONStringify(ctx,argv[argc-1],JS_UNDEFINED,JS_UNDEFINED));
                if(!JS_IsString(wire.value))self.reject("host","Expected JSON command");
                Text request(ctx,wire.value);
                if(!request.bytes)self.reject("host","Cannot encode request");
                const std::string_view input(request.bytes,request.length);
                auto result=op==FrameCall ? self.frame_request(self.integer(argv[0],"frame"),input)
                                          : self.request(op,input);
                return JS_ParseJSON(ctx,result.c_str(),result.size(),"host");
            }
            if (op == Continue) {
                auto arg = self.encode(argv[0],"next",self.next_fp_);
                return self.decode(self.resume(arg),self.next_fp_);
            }
            const auto name = self.key(argv[0]);
            if (op == Invoke) {
                if (!JS_IsFunction(ctx,argv[2]) || !self.intercept) self.reject(name,"invalid call site");
                const bool fp = name.ends_with("(f32)->f32");
                const auto arg = self.encode(argv[1], name, fp);
                const auto result = self.intercept(name,arg,[&](int32_t input) {
                    JSValue x = self.decode(input,fp);
                    Value out(ctx,JS_Call(ctx,argv[2],JS_UNDEFINED,1,&x));
                    self.check(name);
                    return self.encode(out.value,name,fp);
                });
                return self.decode(result,fp);
            }
            if (op == Setting) return self.setting(name);
            if (op == Service) {
                if (!self.service) self.reject(name, "service dispatcher is not bound");
                const auto method = self.key(argv[1]);
                const auto input = self.integer(argv[2], method);
                const auto provider = argc == 4 ? self.key(argv[3]) : std::string{};
                return JS_NewInt32(ctx, self.service(name, method, input, provider));
            }
            const auto input = self.integer(argv[1], name);
            if (op == AfterCall) return JS_NewInt32(ctx, self.after_(name, input));
            if (name.starts_with("__pal4_body_")) self.reject(name,"reserved Wasm export");
            return JS_NewInt32(ctx, self.wasm_call(name, input, false, false));
        } catch (...) {
            self.pending_ = std::current_exception();
            return JS_ThrowInternalError(ctx, "guest callback failed");
        }
    }

    // wasm3 cannot re-enter its active stack. Compiler-extracted, pure leaf
    // bodies have no memory/global dependencies, so use a separate stack.
    int32_t leaf(int32_t index, int32_t value) {
        if (!leaves_) {
            auto child = std::make_unique<Interpreters>(package_);
            child->load_wasm(package_.manifest.at("wasm").get<std::string>());
            leaves_ = std::move(child);
        }
        return leaves_->wasm_call("__pal4_body_"+std::to_string(index),value,false,false);
    }

    template<Bridge operation>
    static const void* observe(IM3Runtime runtime, IM3ImportContext, uint64_t* stack, void*) noexcept {
        auto& self = *static_cast<Interpreters*>(m3_GetUserData(runtime));
        try {
            // wasm3 raw ABI: one result slot followed by two i32 arguments.
            int32_t index{}, value{};
            std::memcpy(&index, stack + 1, sizeof(index));
            if constexpr(operation==FrameCall || operation==Objects || operation==Services){
                uint32_t io[4]{};
                for(unsigned i=0;i<4;++i)std::memcpy(io+i,stack+(operation==FrameCall?2:1)+i,4);
                uint32_t size{};
                auto* mem=m3_GetMemory(runtime,&size,0);
                auto valid=[&](uint32_t at,uint32_t n){return at<=size && n<=size-at && n<=65536;};
                if(!mem || !valid(io[0],io[1]) || !valid(io[2],io[3]))self.reject("host","Invalid Wasm buffers");
                const std::string input(reinterpret_cast<const char*>(mem+io[0]),io[1]);
                auto reply=operation==FrameCall ? self.frame_request(index,input) : self.request(operation,input);
                if(reply.size()>io[3])self.reject("host","Wasm output buffer too small");
                const auto n=static_cast<int32_t>(reply.size());
                std::memcpy(mem+io[2],reply.data(),reply.size());
                std::memcpy(stack,&n,sizeof(n));
                return nullptr;
            }
            if constexpr (operation == Continue) {
                const auto result = self.resume(index);
                std::memcpy(stack,&result,sizeof(result));
                return nullptr;
            }
            std::memcpy(&value, stack + 2, sizeof(value));
            const auto& manifest = self.package_.manifest;
            if (index <= 0 || !manifest.contains("functions") ||
                static_cast<size_t>(index) > manifest.at("functions").size())
                self.reject("wasm", "function index outside manifest.functions");
            const auto& fn = manifest.at("functions").at(static_cast<size_t>(index - 1));
            const auto& key = fn.at("key").get_ref<const std::string&>();
            if (!self.intercept || !self.after_) self.reject(key,"not a pure leaf body");
            const auto result = operation == Invoke ?
                self.intercept(key,value,[&](int32_t arg){ return self.leaf(index,arg); }) :
                self.after_(key,value);
            std::memcpy(stack, &result, sizeof(result));
            return nullptr;
        } catch (...) {
            self.pending_ = std::current_exception();
            return "pal4 hook failed";
        }
    }

    const std::string& file(const std::string& path) const {
        auto it = package_.files.find(path);
        if (it == package_.files.end()) reject(path, "missing verified guest file");
        return it->second;
    }

    void load_wasm(const std::string& path) {
        input_ = guest_detail::prepare_wasm(file(path), id_);
        env_ = m3_NewEnvironment();
        if (!env_) reject(path, "cannot create wasm3 environment");
        wasm_ = m3_NewRuntime(env_, 64 * 1024, this);
        if (!wasm_) reject(path, "cannot create wasm3 runtime");
        IM3Module module{};
        if (auto error = m3_ParseModule(env_, &module,
                reinterpret_cast<const uint8_t*>(input_.bytes.data()), static_cast<uint32_t>(input_.bytes.size())))
            reject(path, error);
        if (auto error = m3_LoadModule(wasm_, module)) {
            m3_FreeModule(module);
            reject(path, error);
        }
        if (input_.imports_after)
            if (auto error = m3_LinkRawFunction(module, "pal4", "after", "i(ii)", observe<AfterCall>))
                reject(path, error);
        if (input_.imports_invoke)
            if (auto error = m3_LinkRawFunction(module, "pal4", "invoke", "i(ii)", observe<Invoke>))
                reject(path, error);
        if(input_.imports_frame)
            if(auto error=m3_LinkRawFunction(module,"pal4","frame","i(iiiii)",observe<FrameCall>))
                reject(path,error);
        if(input_.imports_objects)
            if(auto error=m3_LinkRawFunction(module,"pal4","objects","i(iiii)",observe<Objects>))
                reject(path,error);
        if(input_.imports_services)
            if(auto error=m3_LinkRawFunction(module,"pal4","services","i(iiii)",observe<Services>))
                reject(path,error);
        if (input_.imports_next)
            if (auto error = m3_LinkRawFunction(module, "pal4", "next", "i(i)", observe<Continue>))
                reject(path, error);
        if (auto error = m3_CompileModule(module)) reject(path, error);
    }

    int32_t wasm_call(const std::string& name, int32_t arg, bool init, bool validate) {
        if (!wasm_) reject(name, "no such JS function or Wasm export", true);
        if (inside_wasm_) reject(name, "cannot reenter a running wasm3 instance");
        IM3Function fn{};
        if (auto error = m3_FindFunction(&fn, wasm_, name.c_str())) reject(name, error, true);
        if (m3_GetRetCount(fn) != 1 || m3_GetRetType(fn, 0) != c_m3Type_i32 ||
            m3_GetArgCount(fn) != (init ? 0u : 1u) || (!init && m3_GetArgType(fn, 0) != c_m3Type_i32))
            reject(name, init ? "expected Wasm () -> i32" : "expected Wasm (i32) -> i32", true);
        if (validate) return 0;

        inside_wasm_ = true;
        const auto error = init ? m3_CallV(fn) : m3_CallV(fn, arg);
        inside_wasm_ = false;
        if (pending_) check(name);
        if (error) reject(name, error);
        int32_t result{};
        if (auto problem = m3_GetResultsV(fn, &result)) reject(name, problem);
        return result;
    }

    void load_js() {
        const auto& source = file("dist/main.js");
        js_ = JS_NewRuntime();
        if (!js_) reject("entry", "cannot create QuickJS runtime");
        JS_SetMemoryLimit(js_, 16 * 1024 * 1024);
        JS_SetMaxStackSize(js_, 256 * 1024);
        JS_SetInterruptHandler(js_, interrupt, this);
        ctx_ = JS_NewContext(js_);
        if (!ctx_) reject("entry", "cannot create QuickJS context");
        JS_SetContextOpaque(ctx_, this);
        Value global(ctx_, JS_GetGlobalObject(ctx_));
        auto bind = [&](const char* name, int arity, Bridge op) {
            JSValue fn = JS_NewCFunctionMagic(ctx_, bridge, name, arity, JS_CFUNC_generic_magic, op);
            if (JS_IsException(fn) || JS_DefinePropertyValueStr(ctx_, global.value, name, fn, 0) < 0)
                reject(name, "cannot install host bridge");
        };
        bind("modSetting", 1, Setting);
        bind("modAfter", 2, AfterCall);
        bind("modInvoke", 3, Invoke);
        bind("modNext", 1, Continue);
        bind("modFrame", 2, FrameCall);
        bind("modWasm", 2, WasmCall);
        bind("modService", 3, Service);
        Value host(ctx_,JS_NewObject(ctx_));
        if (JS_IsException(host.value)) reject("host","Cannot create host API");
        for (const auto& [name,op] : {std::pair{"objects",Objects},std::pair{"services",Services}}) {
            auto fn=JS_NewCFunctionMagic(ctx_,bridge,name,1,JS_CFUNC_generic_magic,op);
            if (JS_IsException(fn) || JS_DefinePropertyValueStr(ctx_,host.value,name,fn,0)<0)
                reject(name,"Cannot bind host API");
        }
        if (JS_DefinePropertyValueStr(ctx_,global.value,"host",JS_DupValue(ctx_,host.value),0)<0)
            reject("host","Cannot install host API");
        Value script(ctx_, JS_Eval(ctx_, source.c_str(), source.size(), "dist/main.js", JS_EVAL_TYPE_GLOBAL));
        check("dist/main.js");
        if (JS_IsException(script.value)) reject("dist/main.js", "script evaluation failed");
    }

    int32_t dispatch(const std::string& name, int32_t value, bool init, bool validate, bool fp = false,
                     bool require_i32 = false) {
        if (name.starts_with("__pal4_body_")) reject(name,"reserved Wasm export",true);
        if (name.empty() || name.find('\0') != name.npos) reject(name, "invalid function name", true);
        if (!ctx_) return wasm_call(name, value, init, validate);

        Value global(ctx_, JS_GetGlobalObject(ctx_));
        const auto atom = JS_NewAtomLen(ctx_, name.data(), name.size());
        if (atom == JS_ATOM_NULL) reject(name, "cannot look up function", true);
        JSPropertyDescriptor desc{};
        const auto found = JS_GetOwnProperty(ctx_, &desc, global.value, atom);
        JS_FreeAtom(ctx_, atom);
        if (found < 0) check(name);
        if (!found && !init) {
            if (name=="physical" && package_.manifest.value("provides",Json::object()).contains("combat.physical"))
                reject(name,"combat.physical requires a TypeScript entry",true);
            return wasm_call(name, value, false, validate);
        }
        if (found <= 0) reject(name, "missing JS function", true);

        Value fn(ctx_, desc.value), getter(ctx_, desc.getter), setter(ctx_, desc.setter);
        if (!JS_IsFunction(ctx_, fn.value)) reject(name, "expected a JS function", true);
        Value arity(ctx_, JS_GetPropertyStr(ctx_, fn.value, "length"));
        check(name);
        if (integer(arity.value, name) != (init ? 0 : 1)) reject(name, "wrong JS function arity", true);
        if (require_i32) {
            // Wasm exports were verified by wasm_call. JS arity alone cannot
            // distinguish a numeric function from a built-in or object handler.
            bool declared=false;
            if (package_.manifest.contains("functions"))
                for (const auto& fn:package_.manifest.at("functions"))
                    if (fn.at("language")=="ts" && fn.at("name")==name &&
                        fn.at("key").get_ref<const std::string&>().ends_with("(i32)->i32")) declared=true;
            if (!declared) fail("hook.type",id_,name,"Expected an indexed TypeScript (i32)->i32 function");
        }
        if (validate) return 0;
        JSValue arg = decode(value, fp);
        Value out(ctx_, JS_Call(ctx_, fn.value, JS_UNDEFINED, init ? 0 : 1, &arg));
        check(name);
        if (JS_IsException(out.value)) reject(name, "JavaScript call failed");
        return encode(out.value, name, fp);
    }

public:
    explicit Interpreters(const Package& package)
        : package_(package), id_(package.manifest.at("id").get<std::string>()) {}
    ~Interpreters() override {
        if (wasm_) m3_FreeRuntime(wasm_);
        if (env_) m3_FreeEnvironment(env_);
        if (ctx_) JS_FreeContext(ctx_);
        if (js_) JS_FreeRuntime(js_);
    }

    Json start(const Json& settings, After after) override {
        if (js_ || wasm_) reject("init", "guest already initialized");
        CallScope scope(*this);
        settings_ = settings;
        after_ = std::move(after);
        const auto& manifest = package_.manifest;
        if (manifest.contains("wasm")) load_wasm(manifest.at("wasm").get_ref<const std::string&>());
        if (manifest.contains("entry")) load_js();
        if (!ctx_ && !wasm_) reject("init", "content-only package needs no guest");
        const auto result = dispatch("init", 0, true, false);
        started_ = true;
        auto modules = Json::array();
        if (ctx_) modules.push_back("js");
        if (wasm_) modules.push_back("wasm");
        return {{"modules", modules}, {"result", result}};
    }
    bool supports_live_settings() const noexcept override { return true; }
    void update_live_settings(const Json& values) override { settings_=values; }
    void check_handler(const std::string& name) override {
        if (!started_) reject(name, "guest has not started");
        CallScope scope(*this);
        (void)dispatch(name, 0, false, true);
    }
    void check_i32_handler(const std::string& name) override {
        if (!started_) reject(name, "guest has not started");
        CallScope scope(*this);
        (void)dispatch(name, 0, false, true, false, true);
    }
    int32_t call(const std::string& name, int32_t value) override {
        if (!started_) reject(name, "guest has not started");
        CallScope scope(*this);
        return dispatch(name, value, false, false);
    }
    Json structured(const std::string& name,const Json* input) override {
        if(!started_ || name.empty() || name.starts_with("__pal4_body_") ||
           name.find('\0')!=name.npos) reject(name,"Invalid JSON export",true);
        CallScope scope(*this);
        constexpr uint32_t limit=65536;
        const std::string wire=input?input->dump():std::string{};
        if(wire.size()>limit)reject(name,"JSON input too large");
        if(ctx_) {
            Value global(ctx_,JS_GetGlobalObject(ctx_));
            const auto atom=JS_NewAtomLen(ctx_,name.data(),name.size());
            if(atom==JS_ATOM_NULL)reject(name,"Cannot look up JSON function");
            JSPropertyDescriptor desc{};
            const auto found=JS_GetOwnProperty(ctx_,&desc,global.value,atom);
            JS_FreeAtom(ctx_,atom);
            if(found<0)check(name);
            if(found>0) {
                Value fn(ctx_,desc.value),getter(ctx_,desc.getter),setter(ctx_,desc.setter);
                if(!JS_IsFunction(ctx_,fn.value))reject(name,"Expected a JSON function",true);
                Value arity(ctx_,JS_GetPropertyStr(ctx_,fn.value,"length"));
                check(name);
                if(integer(arity.value,name)!=1)reject(name,"Expected (JSON) -> JSON",true);
                if(!input)return nullptr;
                Value arg(ctx_,JS_ParseJSON(ctx_,wire.c_str(),wire.size(),"service.json"));
                check(name);
                Value out(ctx_,JS_Call(ctx_,fn.value,JS_UNDEFINED,1,&arg.value));
                check(name);
                Value encoded(ctx_,JS_JSONStringify(ctx_,out.value,JS_UNDEFINED,JS_UNDEFINED));
                check(name);
                if(!JS_IsString(encoded.value))reject(name,"Expected a JSON result");
                Text text(ctx_,encoded.value);
                if(!text.bytes || !text.length || text.length>limit)reject(name,"Invalid JSON result size");
                return parse_json({text.bytes,text.length},"service.json");
            }
        }
        wasm_call("pal4_json_buffer",0,false,true);
        IM3Function fn{};
        if(auto error=m3_FindFunction(&fn,wasm_,name.c_str()))reject(name,error,true);
        if(m3_GetRetCount(fn)!=1 || m3_GetRetType(fn,0)!=c_m3Type_i32 || m3_GetArgCount(fn)!=4)
            reject(name,"Expected Wasm JSON (ptr,len,ptr,cap) -> count",true);
        for(unsigned i=0;i<4;++i)
            if(m3_GetArgType(fn,i)!=c_m3Type_i32)reject(name,"Expected Wasm i32 argument",true);
        if(!input)return nullptr;
        const auto length=static_cast<uint32_t>(wire.size());
        const auto need=length+limit;
        const auto address=static_cast<uint32_t>(wasm_call("pal4_json_buffer",static_cast<int32_t>(need),false,false));
        auto memory=[&] {
            uint32_t size{};
            auto* mem=m3_GetMemory(wasm_,&size,0);
            if(!address || !mem || address>size || need>size-address)reject(name,"Invalid Wasm JSON workspace");
            return mem+address;
        };
        auto* base=memory();
        std::memcpy(base,wire.data(),length);
        std::memset(base+length,0,limit);
        inside_wasm_=true;
        const auto problem=m3_CallV(fn,address,length,address+length,limit);
        inside_wasm_=false;
        if(pending_)check(name);
        if(problem)reject(name,problem);
        int32_t written{};
        if(auto error=m3_GetResultsV(fn,&written))reject(name,error);
        if(written<=0 || static_cast<uint32_t>(written)>limit)reject(name,"Invalid Wasm JSON result size");
        return parse_json({reinterpret_cast<const char*>(memory()+length),static_cast<size_t>(written)},"service.json");
    }
    void batch(const std::string& name, std::span<int32_t> values) override {
        if (!started_ || values.size()>4096 || name.empty() || name.starts_with("__pal4_body_") ||
            name.find('\0')!=name.npos) reject(name,"Invalid batch request");
        CallScope scope(*this);
        if (ctx_) {
            Value global(ctx_,JS_GetGlobalObject(ctx_));
            const auto atom=JS_NewAtomLen(ctx_,name.data(),name.size());
            if(atom==JS_ATOM_NULL)reject(name,"Cannot look up batch function");
            JSPropertyDescriptor desc{};
            const auto found=JS_GetOwnProperty(ctx_,&desc,global.value,atom);
            JS_FreeAtom(ctx_,atom);
            if(found<0)check(name);
            if(found>0){
                Value fn(ctx_,desc.value),getter(ctx_,desc.getter),setter(ctx_,desc.setter);
                if(!JS_IsFunction(ctx_,fn.value))reject(name,"Expected a batch function",true);
                Value arity(ctx_,JS_GetPropertyStr(ctx_,fn.value,"length"));
                check(name);
                if(integer(arity.value,name)!=1)reject(name,"Expected (Int32Array) -> void",true);
                if(values.empty())return;
                // Never let a retained view reference a host vector after the call.
                Value buffer(ctx_,JS_NewArrayBufferCopy(ctx_,reinterpret_cast<const uint8_t*>(values.data()),
                                                        values.size_bytes()));
                check(name);
                // QuickJS's direct C constructor reads all three slots for an
                // ArrayBuffer. Unlike JS_Call it does not pad missing arguments.
                JSValue args[]={buffer.value,JS_NewInt32(ctx_,0),
                                JS_NewInt32(ctx_,static_cast<int32_t>(values.size()))};
                Value view(ctx_,JS_NewTypedArray(ctx_,3,args,JS_TYPED_ARRAY_INT32));
                check(name);
                size_t offset{},length{},stride{};
                Value backing(ctx_,JS_GetTypedArrayBuffer(ctx_,view.value,&offset,&length,&stride));
                check(name);
                if(offset!=0 || length!=values.size_bytes() || stride!=sizeof(int32_t) ||
                   JS_VALUE_GET_PTR(backing.value)!=JS_VALUE_GET_PTR(buffer.value))
                    reject(name,"Unexpected i32 batch view");
                Value result(ctx_,JS_Call(ctx_,fn.value,JS_UNDEFINED,1,&view.value));
                check(name);
                size_t size{};
                auto* bytes=JS_GetArrayBuffer(ctx_,&size,buffer.value);
                check(name);
                if(!bytes || size!=values.size_bytes() || !JS_IsUndefined(result.value))
                    reject(name,"Batch must mutate the supplied Int32Array in place and return void");
                std::memcpy(values.data(),bytes,size);
                return;
            }
        }
        // The workspace is supplied by the module, not an assumed unused
        // region of linear memory. Reacquire memory after a possible grow.
        wasm_call("pal4_batch_buffer",0,false,true);
        IM3Function fn{};
        if(auto error=m3_FindFunction(&fn,wasm_,name.c_str()))reject(name,error,true);
        if(m3_GetRetCount(fn)!=1 || m3_GetRetType(fn,0)!=c_m3Type_i32 ||
           m3_GetArgCount(fn)!=2 || m3_GetArgType(fn,0)!=c_m3Type_i32 || m3_GetArgType(fn,1)!=c_m3Type_i32)
            reject(name,"Expected Wasm (i32*, i32 count) -> i32 count",true);
        if(values.empty())return;
        const auto count=static_cast<int32_t>(values.size());
        const auto address=static_cast<uint32_t>(wasm_call("pal4_batch_buffer",count,false,false));
        auto memory=[&]{
            uint32_t size{};
            auto* mem=m3_GetMemory(wasm_,&size,0);
            if(!address || address%4 || !mem || address>size || values.size_bytes()>size-address)
                reject(name,"Invalid Wasm batch buffer");
            return mem+address;
        };
        std::memcpy(memory(),values.data(),values.size_bytes());
        inside_wasm_=true;
        const auto problem=m3_CallV(fn,address,count);
        inside_wasm_=false;
        if(pending_)check(name);
        if(problem)reject(name,problem);
        int32_t written{};
        if(auto error=m3_GetResultsV(fn,&written))reject(name,error);
        if(written!=count)reject(name,"Incomplete Wasm batch");
        std::memcpy(values.data(),memory(),values.size_bytes());
    }
    int32_t transform(const std::string& name, int32_t bits, bool fp, const Next& next) override {
        CallScope scope(*this);
        struct Restore {
            Interpreters& guest;
            const Next* prior;
            bool fp;
            ~Restore() { guest.next_ = prior; guest.next_fp_ = fp; }
        } restore{*this,next_,next_fp_};
        next_ = &next;
        next_fp_ = fp;
        return dispatch(name,bits,false,false,fp);
    }
    Json physical(const Json& input) override {
        if (!ctx_ || !started_) reject("physical","missing TypeScript provider");
        CallScope scope(*this);
        Value global(ctx_,JS_GetGlobalObject(ctx_));
        Value fn(ctx_,JS_GetPropertyStr(ctx_,global.value,"physical"));
        const auto text = input.dump();
        Value arg(ctx_,JS_ParseJSON(ctx_,text.data(),text.size(),"physical"));
        check("physical");
        Value out(ctx_,JS_Call(ctx_,fn.value,JS_UNDEFINED,1,&arg.value));
        check("physical");
        Json pair;
        for (auto name : {"main","secondary"}) {
            Value field(ctx_,JS_GetPropertyStr(ctx_,out.value,name));
            check(name);
            pair[name] = std::bit_cast<float>(encode(field.value,name,true));
        }
        return pair;
    }
};
} // namespace

std::unique_ptr<Guest> make_guest(const Package& package) {
    return std::make_unique<Interpreters>(package);
}
} // namespace pal4::mods
