#include "../launcher_text.h"
#include <cassert>

int main() {
    @autoreleasepool {
        for (NSString *port in @[@"iOS", @"macOS"]) {
            NSString *about = pal4::apple::AboutText(port, @"1.2.3", @"4.5.6", @"日期", @"abc");
            assert([about containsString:@"核心版本 4.5.6\n构建日期 日期"]);
            assert([about containsString:@"开源仙剑4 · OpenPAL4"]);
            assert([about hasSuffix:[NSString stringWithUTF8String:pal4::launcher::ui::about]]);
        }
        NSString *hint = pal4::apple::DataErrorText("目录「仙剑」缺少数据");
        assert([hint hasPrefix:@"目录「仙剑」缺少数据\n\n"]);
        assert([hint hasSuffix:[NSString stringWithUTF8String:pal4::launcher::ui::help]]);
        assert(![hint containsString:@"�"]);
    }
}
