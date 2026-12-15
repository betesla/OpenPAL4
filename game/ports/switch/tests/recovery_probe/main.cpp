#include "../../error_recovery.h"
#include <csignal>
#include <cstring>
#include <exception>
#include <stdexcept>
int main(int argc,char** argv){
    pal4::dev::InitializeErrorRecovery(PAL4_TEST_VERSION);
    if(argc!=2){pal4::dev::ShutdownErrorRecovery();return 0;}
    try {
        if(std::strcmp(argv[1],"application")==0)throw std::runtime_error("controlled PAL4 application failure");
        if(std::strcmp(argv[1],"terminate")==0)std::terminate();
        if(std::strcmp(argv[1],"abort")==0)std::raise(SIGABRT);
        if(std::strcmp(argv[1],"cpu")==0)__builtin_trap();
    }catch(const std::exception& error){pal4::dev::ExitAfterError(pal4::dev::RecoveryKind::application,error.what());}
    pal4::dev::ShutdownErrorRecovery();return 0;
}
