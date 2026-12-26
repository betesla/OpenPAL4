#include "../../macos/install_update.h"
#include <cassert>
#include <cstdio>

using namespace pal4::macos::detail;

int main(int argc,char **argv) {
    @autoreleasepool {
        assert(argc==4);
        NSString *channel=@(argv[1]);
        NSURL *manifest=[NSURL fileURLWithPath:@(argv[2])];
        NSURL *zip=[NSURL fileURLWithPath:@(argv[3])];
        NSDictionary *asset=[NSJSONSerialization JSONObjectWithData:[NSData dataWithContentsOfURL:manifest]
                                                           options:0 error:nil];
        assert(asset && [asset[@"file"] isEqual:zip.lastPathComponent]);
        NSFileManager *fm=NSFileManager.defaultManager;
        NSURL *root=[fm.temporaryDirectory URLByAppendingPathComponent:NSUUID.UUID.UUIDString isDirectory:YES];
        assert([fm createDirectoryAtURL:root withIntermediateDirectories:NO attributes:nil error:nil]);
        auto make=[&](NSString *name){
            NSURL *dir=[root URLByAppendingPathComponent:name isDirectory:YES];
            assert([fm createDirectoryAtURL:dir withIntermediateDirectories:NO attributes:nil error:nil]);
            return dir;
        };
        NSURL *stage=make(@"stage");
        assert(StageBundle(zip,stage,asset,channel));
        assert(!StageBundle(zip,stage,asset,channel)); // Never merge into old contents.
        NSString *other=[channel isEqual:@"macos-arm64"]?@"macos-x86_64":@"macos-arm64";
        assert(!StageBundle(zip,make(@"wrong-arch"),asset,other));
        NSMutableDictionary *wrong=[asset mutableCopy];
        wrong[@"versionCode"]=@([asset[@"versionCode"] integerValue]+1);
        assert(!StageBundle(zip,make(@"wrong-version"),wrong,channel));
        NSURL *next=[stage URLByAppendingPathComponent:@"OpenPAL4.app" isDirectory:YES];
        NSURL *old=make(@"Installed.app");
        NSURL *marker=[old URLByAppendingPathComponent:@"previous"];
        NSURL *binary=[old URLByAppendingPathComponent:@"Contents/MacOS/OpenPAL4"];
        assert([@"previous" writeToURL:marker atomically:YES encoding:NSUTF8StringEncoding error:nil]);
        assert(!ExchangeBundles(old,[root URLByAppendingPathComponent:@"missing.app"]));
        assert([fm fileExistsAtPath:marker.path]);
        assert(ExchangeBundles(old,next));
        assert([fm isExecutableFileAtPath:binary.path] && ![fm fileExistsAtPath:marker.path]);
        assert(ExchangeBundles(old,next)); // Simulate failed relaunch.
        assert([fm fileExistsAtPath:marker.path] && ![fm fileExistsAtPath:binary.path]);
        assert([fm removeItemAtURL:root error:nil]);
        std::puts("macOS update: signed bundle, architecture, build, atomic handoff and rollback passed");
    }
}
