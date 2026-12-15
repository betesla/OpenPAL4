#pragma once
// Host tests only. Never included by the real Switch target.
#define OPENSSL_SUPPRESS_DEPRECATED
#include <openssl/sha.h>
#include <cstddef>
#include <cstdint>
using Result=std::uint32_t;
#define R_SUCCEEDED(value) ((value)==0)
#define R_FAILED(value) ((value)!=0)
using Sha256Context=SHA256_CTX;
inline void sha256ContextCreate(Sha256Context* context){SHA256_Init(context);}
inline void sha256ContextUpdate(Sha256Context* context,const void* data,std::size_t size){SHA256_Update(context,data,size);}
inline void sha256ContextGetHash(Sha256Context* context,void* output){SHA256_Final(static_cast<unsigned char*>(output),context);}
inline void fsdevMountSdmc(){}
inline void consoleInit(void*){}
inline void consoleExit(void*){}
inline void consoleUpdate(void*){}
inline constexpr int HidNpadStyleSet_NpadStandard=1,HidNpadButton_A=1,HidNpadButton_Plus=2,HidNpadButton_X=4,HidNpadButton_Y=8;
struct PadState{};
inline void padConfigureInput(int,int){}
inline void padInitializeDefault(PadState*){}
inline void padUpdate(PadState*){}
inline unsigned padGetButtonsDown(PadState*){return 0;}
inline bool appletMainLoop(){return false;}
inline Result socketInitializeDefault(){return 0;}
inline void socketExit(){}
inline bool envHasNextLoad(){return true;}
inline Result envSetNextLoad(const char*,const char*){return 0;}
inline void svcSleepThread(std::int64_t){}
