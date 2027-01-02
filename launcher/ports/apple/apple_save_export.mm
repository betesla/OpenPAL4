#include "apple_save_export.h"
#include "launcher/core/import/save_export.h"
#include <fstream>
#include <stdio.h>
#include <stdexcept>
#ifdef PAL4_IOS
#import <UIKit/UIKit.h>
#else
#import <AppKit/AppKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#endif

namespace pal4::apple {
namespace {
NSString *PackageName() {
    NSDateFormatter *format = [NSDateFormatter new];
    format.locale = [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
    format.dateFormat = @"yyyyMMdd-HHmmss-SSS";
    return [NSString stringWithFormat:@"OpenPAL4-%@.pal4save", [format stringFromDate:NSDate.date]];
}

#ifdef PAL4_IOS
void Share(ExportHost *host, NSURL *file, void (^completion)(NSString *)) {
    if (!host.view.window || host.presentedViewController) {
        completion(@"无法打开分享面板，请重试。");
        return;
    }
    UIActivityViewController *share = [[UIActivityViewController alloc]
        initWithActivityItems:@[file] applicationActivities:nil];
    share.popoverPresentationController.sourceView = host.view;
    const CGRect bounds = host.view.bounds;
    share.popoverPresentationController.sourceRect =
        CGRectMake(CGRectGetMidX(bounds), CGRectGetMidY(bounds), 1, 1);
    share.completionWithItemsHandler = ^(UIActivityType, BOOL completed, NSArray *, NSError *error) {
        completion(error ? error.localizedDescription : completed ? @"存档包已导出。" : @"已取消导出。");
    };
    [host presentViewController:share animated:YES completion:nil];
}
#endif

void WritePackage([[maybe_unused]] ExportHost *host, launcher::DataLocations locations, NSURL *target,
                  void (^progress)(int), void (^completion)(NSString *)) {
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        @autoreleasepool {
            NSFileManager *manager = NSFileManager.defaultManager;
            NSError *error = nil;
            // A unique private directory on the destination volume. Never open
            // the chosen destination for writing, even after panel confirmation.
            NSURL *scratch = [manager URLForDirectory:NSItemReplacementDirectory
                inDomain:NSUserDomainMask appropriateForURL:target.URLByDeletingLastPathComponent
                create:YES error:&error];
            if (!scratch) {
                dispatch_async(dispatch_get_main_queue(), ^{
                    completion(error.localizedDescription ?: @"无法创建临时目录。");
                });
                return;
            }
            NSURL *file = [scratch URLByAppendingPathComponent:target.lastPathComponent];
            void (^finish)(NSString *) = ^(NSString *message) {
                dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
                    [manager removeItemAtURL:scratch error:nil];
                    dispatch_async(dispatch_get_main_queue(), ^{ completion(message); });
                });
            };
            try {
                std::ofstream output(file.fileSystemRepresentation, std::ios::binary);
                if (!output)
                    throw std::runtime_error("无法创建临时存档包。");
                int last = -1;
                launcher::ExportSavePackage(locations, output, [&](std::uint64_t done, std::uint64_t total) {
                    const int percent = static_cast<int>(done * 99 / total);
                    if (percent != last) {
                        last = percent;
                        dispatch_async(dispatch_get_main_queue(), ^{ progress(percent); });
                    }
                    return true;
                });
                output.close();
                if (!output)
                    throw std::runtime_error("无法写入存档包，请检查剩余空间。");
            } catch (const std::exception &e) {
                finish([NSString stringWithUTF8String:e.what()] ?: @"导出存档失败。");
                return;
            }
#ifdef PAL4_IOS
            dispatch_async(dispatch_get_main_queue(), ^{
                progress(100);
                Share(host, file, finish);
            });
#else
            if (renamex_np(file.fileSystemRepresentation, target.fileSystemRepresentation, RENAME_EXCL)) {
                finish(@"无法保存，未覆盖已有文件。请换用新的文件名或位置。");
                return;
            }
            dispatch_async(dispatch_get_main_queue(), ^{ progress(100); });
            finish([NSString stringWithFormat:@"存档已导出到 %@。", target.path]);
#endif
        }
    });
}
}

void ExportSaves(ExportHost *host, const launcher::DataLocations &locations,
                 void (^progress)(int), void (^completion)(NSString *)) {
#ifdef PAL4_IOS
    NSURL *target = [NSFileManager.defaultManager.temporaryDirectory URLByAppendingPathComponent:PackageName()];
    WritePackage(host, locations, target, progress, completion);
#else
    NSWindow *window = host.view.window;
    if (!window) {
        completion(@"无法打开保存面板，请重试。");
        return;
    }
    NSSavePanel *panel = NSSavePanel.savePanel;
    panel.allowedContentTypes = @[[UTType typeWithFilenameExtension:@"pal4save"]];
    panel.nameFieldStringValue = PackageName();
    panel.message = @"请选择新文件名，导出普通存档和同槽预览图。不会覆盖已有文件。";
    const auto source = locations;
    [panel beginSheetModalForWindow:window completionHandler:^(NSModalResponse response) {
        if (response != NSModalResponseOK || !panel.URL) {
            completion(@"已取消导出。");
            return;
        }
        if (![panel.URL.pathExtension.lowercaseString isEqualToString:@"pal4save"]) {
            completion(@"请使用 .pal4save 文件名。");
            return;
        }
        WritePackage(host, source, panel.URL, progress, completion);
    }];
#endif
}
}
