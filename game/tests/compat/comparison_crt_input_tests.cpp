#include "core/compat/native_crt_random.h"
#include <cassert>
#include <sstream>
#include <string_view>
#include <iostream>

int main(int argc,char** argv){
    assert(argc==2);
    const bool controlled=std::string_view(argv[1])=="fixed";
    _putenv_s("PAL4_COMPARE_SCRIPTED_INPUT","1");
    _putenv_s("PAL4_COMPARE_CRT_TRACE","1");
    _putenv_s("PAL4_COMPARE_CRT_INPUT",controlled?"16384":"");
    using Input=pal4::ComparisonCrtInput;
    assert(!Input::Parse(nullptr,false,false).Enabled());
    for(const auto* text:{"-1","32768","99999999999999999999","x","1x"," 1"}){
        bool rejected=false;try{(void)Input::Parse(text,true,true);}catch(const std::invalid_argument&){rejected=true;}
        assert(rejected);
    }
    for(const auto flags:{std::pair{false,true},std::pair{true,false}}){
        bool rejected=false;try{(void)Input::Parse("0",flags.first,flags.second);}catch(const std::invalid_argument&){rejected=true;}
        assert(rejected);
    }
    assert(Input::Parse("0",true,true).Apply(17)==0);
    assert(Input::Parse("32767",true,true).Apply(17)==32767);
    std::srand(7u);const auto expected_raw=std::rand(),expected_next=std::rand();
    pal4::NativeCrtSeedRandom(7u,"input_test");
    const auto returned=pal4::NativeCrtRandom("input_test");
    assert(returned==(controlled?16384:expected_raw));
    assert(std::rand()==expected_next); // Exactly one real CRT draw, no state compensation.
    std::ostringstream out;pal4::GetComparisonCrtTrace().Write(out);
    const auto json=out.str();
    assert(json.find("\"kind\":0,\"value\":"+std::to_string(expected_raw))!=std::string::npos);
    assert((json.find("\"input_control\"")!=std::string::npos)==controlled);
    assert((json.find("\"returned_value\":16384")!=std::string::npos)==controlled);
    std::cout<<"PASS: "<<(controlled?"controlled":"natural")
             <<" input; one public CRT draw; raw and returned values remain distinguishable\n";
}
