#include "install_update.h"
#import <AppKit/AppKit.h>
#include <mach-o/loader.h>
#include <stdio.h>
#include <sys/stat.h>

namespace pal4::macos {
namespace {
bool RunTool(NSString *path, NSArray<NSString *> *arguments) {
    NSTask *task=[NSTask new];
    task.executableURL=[NSURL fileURLWithPath:path];
    task.arguments=arguments;
    task.standardInput=NSFileHandle.fileHandleWithNullDevice;
    if(![task launchAndReturnError:nil])return false;
    [task waitUntilExit];
    return task.terminationReason==NSTaskTerminationReasonExit && task.terminationStatus==0;
}
bool Directory(NSURL *url) {
    struct stat st{};
    return url.isFileURL && lstat(url.fileSystemRepresentation,&st)==0 && S_ISDIR(st.st_mode);
}
NSDictionary *Info(NSURL *app) {
    return [NSDictionary dictionaryWithContentsOfURL:[app URLByAppendingPathComponent:@"Contents/Info.plist"]
                                              error:nil];
}
bool Player(NSDictionary *info) {
    return [info[@"CFBundleIdentifier"] isEqual:@"org.openpal4.macos"] &&
           [info[@"CFBundleExecutable"] isEqual:@"OpenPAL4"] &&
           [info[@"CFBundlePackageType"] isEqual:@"APPL"];
}
bool ExecutableMatches(NSURL *app, NSString *channel) {
    NSURL *exe=[app URLByAppendingPathComponent:@"Contents/MacOS/OpenPAL4"];
    if(![NSFileManager.defaultManager isExecutableFileAtPath:exe.path])return false;
    NSFileHandle *file=[NSFileHandle fileHandleForReadingFromURL:exe error:nil];
    mach_header_64 header{};
    NSData *bytes=[file readDataUpToLength:sizeof(header) error:nil];
    if(bytes.length!=sizeof(header))return false;
    [bytes getBytes:&header length:sizeof(header)];
    return header.magic==MH_MAGIC_64 && header.filetype==MH_EXECUTE &&
        (([channel isEqual:@"macos-arm64"] && header.cputype==CPU_TYPE_ARM64) ||
         ([channel isEqual:@"macos-x86_64"] && header.cputype==CPU_TYPE_X86_64));
}
}

bool detail::StageBundle(NSURL *zip, NSURL *dir, NSDictionary *asset, NSString *channel) {
    NSFileManager *fm=NSFileManager.defaultManager;
    NSArray *initial=[fm contentsOfDirectoryAtPath:dir.path error:nil];
    if(!zip.isFileURL || !Directory(dir) || !initial || initial.count)return false;
    // macOS bsdtar extracts ZIPs with its default traversal and symlink
    // protections. Never use -P, a shell command, or names from release notes.
    if(!RunTool(@"/usr/bin/tar",@[@"-xf",zip.path,@"-C",dir.path,@"--no-same-owner"]))return false;
    NSArray *entries=[fm contentsOfDirectoryAtPath:dir.path error:nil];
    if(entries.count!=1 || ![entries.firstObject isEqual:@"OpenPAL4.app"])return false;
    NSURL *app=[dir URLByAppendingPathComponent:@"OpenPAL4.app" isDirectory:YES];
    if(!Directory(app))return false;
    __block bool readable=true;
    auto files=[fm enumeratorAtURL:app includingPropertiesForKeys:nil options:0
        errorHandler:^BOOL(NSURL *, NSError *){ readable=false;return NO; }];
    if(!files)return false;
    for(NSURL *item in files){
        struct stat st{};
        if(lstat(item.fileSystemRepresentation,&st)!=0 ||
           !(S_ISDIR(st.st_mode) || (S_ISREG(st.st_mode) && st.st_nlink==1)))return false;
    }
    if(!readable)return false;
    NSDictionary *info=Info(app);
    return Player(info) && [info[@"CFBundleVersion"] isEqual:[asset[@"versionCode"] stringValue]] &&
           [info[@"CFBundleShortVersionString"] isEqual:asset[@"versionName"]] &&
           ExecutableMatches(app,channel) &&
           RunTool(@"/usr/bin/codesign",@[@"--verify",@"--strict",@"--deep",app.path]);
}

bool detail::ExchangeBundles(NSURL *installed, NSURL *staged) {
    // RENAME_SWAP leaves both names intact even on failure. In particular,
    // never fall back to removing the running application or asking for root.
    return Directory(installed) && Directory(staged) &&
        renamex_np(installed.fileSystemRepresentation,staged.fileSystemRepresentation,RENAME_SWAP)==0;
}

void InstallUpdate(NSURL *zip, NSDictionary *asset, void (^done)(UpdateResult, NSURL *)) {
    NSURL *current=NSBundle.mainBundle.bundleURL;
    NSInteger installed=[NSBundle.mainBundle.infoDictionary[@"CFBundleVersion"] integerValue];
    NSFileManager *fm=NSFileManager.defaultManager;
    if(!Directory(current) || ![current.pathExtension.lowercaseString isEqual:@"app"] ||
       !Player(NSBundle.mainBundle.infoDictionary) || installed<1 ||
       [asset[@"versionCode"] integerValue]<=installed){
        done(UpdateResult::invalid,nil);return;
    }
    // Do not replace an app in use by a second game session.
    for(NSRunningApplication *other in [NSRunningApplication runningApplicationsWithBundleIdentifier:@"org.openpal4.macos"]){
        if(other.processIdentifier!=NSProcessInfo.processInfo.processIdentifier &&
           [other.bundleURL.URLByResolvingSymlinksInPath isEqual:current.URLByResolvingSymlinksInPath]){
            done(UpdateResult::manual,zip);return;
        }
    }
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0), ^{
        @autoreleasepool {
            NSURL *dir=[fm URLForDirectory:NSItemReplacementDirectory inDomain:NSUserDomainMask
                        appropriateForURL:current create:YES error:nil];
            if(!dir){
                dispatch_async(dispatch_get_main_queue(),^{ done(UpdateResult::manual,zip); });
                return;
            }
#ifdef __arm64__
            NSString *channel=@"macos-arm64";
#else
            NSString *channel=@"macos-x86_64";
#endif
            const bool valid=detail::StageBundle(zip,dir,asset,channel);
            NSURL *next=[dir URLByAppendingPathComponent:@"OpenPAL4.app" isDirectory:YES];
            dispatch_async(dispatch_get_main_queue(), ^{
                if(!valid){
                    [fm removeItemAtURL:dir error:nil];
                    done(UpdateResult::invalid,nil);return;
                }
                NSDictionary *onDisk=Info(current);
                if(!Player(onDisk) || [onDisk[@"CFBundleVersion"] integerValue]!=installed ||
                   !detail::ExchangeBundles(current,next)){
                    [fm removeItemAtURL:dir error:nil];
                    done(UpdateResult::manual,zip);return;
                }
                NSWorkspaceOpenConfiguration *config=[NSWorkspaceOpenConfiguration configuration];
                config.createsNewApplicationInstance=YES;
                [NSWorkspace.sharedWorkspace openApplicationAtURL:current configuration:config
                    completionHandler:^(NSRunningApplication *app,NSError *error){
                    dispatch_async(dispatch_get_main_queue(), ^{
                        if(!error && app && !app.terminated &&
                           app.processIdentifier!=NSProcessInfo.processInfo.processIdentifier){
                            // The old bundle remains recoverable in Trash. Do not
                            // delete a previous install if moving it there fails.
                            if([fm trashItemAtURL:next resultingItemURL:nil error:nil])
                                [fm removeItemAtURL:dir error:nil];
                            [fm removeItemAtURL:zip error:nil];
                            done(UpdateResult::relaunched,nil);
                        }else if(detail::ExchangeBundles(current,next)){
                            [fm removeItemAtURL:dir error:nil];
                            done(UpdateResult::rolledBack,zip);
                        }else{
                            done(UpdateResult::recovery,next);
                        }
                    });
                }];
            });
        }
    });
}
}
