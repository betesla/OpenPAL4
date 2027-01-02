#include "../launcher_text.h"
#include "../launcher_navigation.h"
#include <cassert>

int main() {
    using namespace pal4::apple::navigation;
    static_assert(Target(Play,0,1,{false,true,false,true})==Imports);
    static_assert(Target(Options,0,1,{true,true,false,true})==Imports);
    static_assert(Target(Imports,0,1,{false,true,false,true})==ShowHelp);
    static_assert(Target(Imports,0,1,{true,true,false,true})==SendReport);
    static_assert(Target(ShowHelp,0,-1,{false,true,false,false})==Imports);
    static_assert(Target(ShowHelp,1,0,{false,true,false,false})==ShowAbout);
    static_assert(Target(SendReport,0,-1,{true,true,false,true})==Imports);
    @autoreleasepool {
        for (NSString *port in @[@"iOS", @"macOS"]) {
            NSString *about = pal4::apple::AboutText(port, @"1.2.3", @"4.5.6", @"日期", @"abc", false);
            assert([about containsString:@"核心版本 4.5.6\n构建日期 日期"]);
            assert([about containsString:@"开源仙剑4 · OpenPAL4"]);
            assert([about containsString:@(pal4::launcher::ui::portInvite)]);
            NSString *notes = pal4::apple::AboutText(port, @"1.2.3", @"4.5.6", @"日期", @"abc", true);
            assert([notes containsString:@(pal4::launcher::ui::thanks)]);
            assert([notes hasSuffix:@(pal4::launcher::ui::noticeLocation)]);
        }
        NSString *hint = pal4::apple::DataErrorText("目录「仙剑」缺少数据");
        assert([hint hasPrefix:@"目录「仙剑」缺少数据\n\n"]);
        assert([hint hasSuffix:[NSString stringWithUTF8String:pal4::launcher::ui::help]]);
        assert(![hint containsString:@"�"]);
    }
}
