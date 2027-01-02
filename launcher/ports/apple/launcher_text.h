#pragma once
#import <Foundation/Foundation.h>
#include "launcher/ui/home.h"

namespace pal4::apple {
// The generated labels are UTF-8. NSString's %s interprets bytes using the
// system encoding, which need not be UTF-8 on either Apple platform.
inline NSString *AboutText(NSString *port, NSString *version, NSString *core,
                           NSString *day, NSString *revision, bool credits) {
    namespace ui = launcher::ui;
    NSString *body = credits
        ? [NSString stringWithFormat:@"特别鸣谢\n%@\n\n项目与许可\n%@%@%@", @(ui::thanks),
            @(ui::projectLicense), @(ui::licenseNote), @(ui::noticeLocation)]
        : [NSString stringWithFormat:@"%@ · OpenPAL4\n%@\n\n%@\n%@\nQQ 群：%@", @(ui::title),
            @(ui::projectNotice), @(ui::joinTeam), @(ui::portInvite), @(ui::qq)];
    return [NSString stringWithFormat:@"%@(%@)  ·  核心版本 %@\n构建日期 %@  ·  Git %@\n\n%@",
            port, version, core, day, revision, body];
}

inline NSString *DataErrorText(const char *message) {
    return [NSString stringWithFormat:@"%@\n\n%@",
            [NSString stringWithUTF8String:message] ?: @"游戏数据不可用", @(launcher::ui::help)];
}
}
