#import <UIKit/UIKit.h>
#import <CoreMotion/CoreMotion.h>
#include "../apple/combat_tilt.h"

#include "../apple/apple_player.h"
#include "ios_window.h"
#include "landscape_frame.h"
#include <SDL_syswm.h>
#include <stdio.h>
#include <stdexcept>

namespace {
namespace fs = std::filesystem;
using pal4::launcher::DataLocations;
__weak UIWindowScene *gameScene;
__weak CMMotionManager *sceneMotion;

void StopMotion() {
    [sceneMotion stopDeviceMotionUpdates];
    [sceneMotion stopGyroUpdates];
    sceneMotion = nil;
}

void WaitForActiveScene() {
    while (!gameScene || gameScene.activationState != UISceneActivationStateForegroundActive) {
        @autoreleasepool {
            [NSRunLoop.currentRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        }
    }
}

class IOSPlayerHost final : public pal4::sdl_game::ApplePlayerHost {
    CMMotionManager *motion_{};
    pal4::sdl_game::CombatTilt tilt_;
    int tiltAxis_{};
    double started_{};
public:
    ~IOSPlayerHost() override { StopMotion(); }

    bool ForceVirtualPad() const override {
        return pal4::sdl_game::appleSettings.forceVirtualPad;
    }
    void SaveForceVirtualPad(bool enabled) override {
        pal4::sdl_game::appleSettings.forceVirtualPad = enabled;
        [NSUserDefaults.standardUserDefaults setBool:enabled forKey:@"ForceVirtualPad"];
    }

    int PollCombatTilt(bool active) override {
        if (!active || !pal4::sdl_game::appleSettings.combatTilt ||
            gameScene.activationState != UISceneActivationStateForegroundActive) {
            if (sceneMotion) StopMotion();
            return 0;
        }
        // Poll the latest sample on SDL's main thread. Nothing is queued
        // across a target change, modal dialog or background transition.
        // UIKit's landscape-left interface has the home edge on the left;
        // the device's positive X axis points down in that orientation.
        const int axis = gameScene.interfaceOrientation == UIInterfaceOrientationLandscapeLeft ? 1 : -1;
        if (!sceneMotion || tiltAxis_ != axis) {
            if (sceneMotion) StopMotion();
            tiltAxis_ = axis;
            if (!motion_) motion_ = [CMMotionManager new];
            sceneMotion = motion_;
            const auto& settings = pal4::sdl_game::appleSettings;
            tilt_ = {settings.tiltDegrees, settings.reverseTilt};
            started_ = NSProcessInfo.processInfo.systemUptime;
            if (motion_.deviceMotionAvailable) {
                motion_.deviceMotionUpdateInterval = .02;
                [motion_ startDeviceMotionUpdates];
            } else if (motion_.gyroAvailable) {
                motion_.gyroUpdateInterval = .02;
                [motion_ startGyroUpdates];
            }
            return 0;
        }
        if (motion_.deviceMotionActive) {
            CMDeviceMotion *sample = motion_.deviceMotion;
            if (!sample || sample.timestamp < started_) return 0;
            const auto q = sample.attitude.quaternion;
            return tilt_.Rotation(sample.timestamp, q.x, q.y, q.z, q.w, axis);
        }
        CMGyroData *sample = motion_.gyroData;
        if (!sample || sample.timestamp < started_) return 0;
        return tilt_.Gyro(sample.timestamp, axis * sample.rotationRate.x);
    }

    fs::path root;
    DataLocations locations;

    IOSPlayerHost() {
        NSURL *support = [NSFileManager.defaultManager URLForDirectory:NSApplicationSupportDirectory
            inDomain:NSUserDomainMask appropriateForURL:nil create:YES error:nil];
        if (!support) throw std::runtime_error("无法创建应用数据目录");
        root = fs::path(support.fileSystemRepresentation) / "OpenPAL4";
        fs::create_directories(root);
    }

    void PrepareResources() {
        // A self-contained build reads assets in place. Never point the
        // importer, save writes or backup settings at the signed bundle.
        const auto bundled = fs::path(NSBundle.mainBundle.resourcePath.fileSystemRepresentation) / "PAL4Data";
        locations = pal4::apple::ResourceLocations(root, bundled);
        if (locations.root == bundled) return;
        fs::create_directories(locations.root);
        // Keep saves eligible for backup, but exclude the re-importable data.
        NSURL *data = [NSURL fileURLWithFileSystemRepresentation:locations.root.c_str()
                                                   isDirectory:YES relativeToURL:nil];
        [data setResourceValue:@YES forKey:NSURLIsExcludedFromBackupKey error:nil];
    }

    pal4::sdl_game::PlayerStartupDefaults Defaults() const override {
        return {locations.root / "gamedata", root / "logs", root, {}, 1280, 720};
    }
    fs::path ShaderPath(std::string_view name) const override {
        return fs::path(NSBundle.mainBundle.resourcePath.fileSystemRepresentation) / name;
    }
};
}

// SDL creates its UIWindow before it belongs to a scene. A portrait frame
// copied from the launcher can outlive the rotation and clip the Metal view.
static bool PortraitBounds(UIWindowScene *scene) {
    const CGSize size = scene.coordinateSpace.bounds.size;
    return size.width < size.height;
}

static void FitGameWindow(UIWindow *window) {
    UIWindowScene *scene = window.windowScene;
    if (!scene || scene != gameScene) return;
    pal4::ios::FitLandscapeFrame(window, scene.coordinateSpace.bounds);
}

@interface PAL4SceneDelegate : UIResponder <UIWindowSceneDelegate>
@property(nonatomic, strong) UIWindow *window;
@end

@implementation PAL4SceneDelegate
- (void)windowScene:(UIWindowScene *)scene didUpdateCoordinateSpace:(id<UICoordinateSpace>)previous
        interfaceOrientation:(UIInterfaceOrientation)orientation traitCollection:(UITraitCollection *)traits {
    if (scene == gameScene) FitGameWindow(self.window);
}
#if __IPHONE_OS_VERSION_MAX_ALLOWED >= 260000
- (void)windowScene:(UIWindowScene *)scene didUpdateEffectiveGeometry:(UIWindowSceneGeometry *)previous API_AVAILABLE(ios(26.0)) {
    if (scene == gameScene) FitGameWindow(self.window);
}
#endif
- (void)sceneWillResignActive:(UIScene *)scene {
    if (scene != gameScene) return;
    StopMotion();
    // Scene-based UIKit apps need not receive UIApplicationDelegate's pause
    // callbacks. Queue work for the game loop, never serialize reentrantly
    // from UIKit while a load or render callback may still be on the stack.
    if (self.window && SDL_WasInit(SDL_INIT_EVENTS)) {
        SDL_Event event{};
        event.type = SDL_APP_WILLENTERBACKGROUND;
        SDL_PushEvent(&event);
    }
}
- (void)sceneDidBecomeActive:(UIScene *)scene {
    if (scene == gameScene && self.window && SDL_WasInit(SDL_INIT_EVENTS)) {
        FitGameWindow(self.window);
        SDL_Event event{};
        event.type = SDL_APP_DIDENTERFOREGROUND;
        SDL_PushEvent(&event);
    }
}
- (void)scene:(UIScene *)scene willConnectToSession:(UISceneSession *)session
        options:(UISceneConnectionOptions *)options {
    gameScene = (UIWindowScene *)scene;
}
@end

namespace pal4::sdl_game {
void AttachIosWindow(SDL_Window* window) {
    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    if (!SDL_GetWindowWMInfo(window, &info)) throw std::runtime_error(SDL_GetError());
    UIWindow *native = info.info.uikit.window;
    native.windowScene = gameScene;
    ((PAL4SceneDelegate *)gameScene.delegate).window = native;
    SDL_ShowWindow(window);
    // The launcher also accepts portrait. Re-evaluate after the SDL controller
    // (landscape only) owns the scene, not while the launcher is still visible.
    if (UIInterfaceOrientationIsPortrait(gameScene.interfaceOrientation) ||
        PortraitBounds(gameScene)) {
        if (@available(iOS 16.0, *)) {
            [native.rootViewController setNeedsUpdateOfSupportedInterfaceOrientations];
            auto *geometry = [[UIWindowSceneGeometryPreferencesIOS alloc]
                initWithInterfaceOrientations:UIInterfaceOrientationMaskLandscape];
            [gameScene requestGeometryUpdateWithPreferences:geometry errorHandler:^(NSError *error) {
                NSLog(@"OpenPAL4 landscape: %@", error.localizedDescription);
            }];
        } else {
            [UIViewController attemptRotationToDeviceOrientation];
        }
        // Give UIKit a chance to finish the asynchronous rotation before
        // SDL creates its Metal view. A denied request must not block startup.
        const double deadline = NSProcessInfo.processInfo.systemUptime + 1.0;
        while (gameScene.activationState == UISceneActivationStateForegroundActive &&
               PortraitBounds(gameScene) &&
               NSProcessInfo.processInfo.systemUptime < deadline) {
            @autoreleasepool {
                [NSRunLoop.mainRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
            }
        }
    }
    FitGameWindow(native);
}

TouchInsets IosTouchInsets(SDL_Window* window) {
    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    if (!SDL_GetWindowWMInfo(window, &info)) return {};
    // Both SDL_GetWindowSize and UIKit use points, even on Retina displays.
    const UIEdgeInsets safe = info.info.uikit.window.safeAreaInsets;
    return {float(safe.left), float(safe.right), float(safe.bottom)};
}

int RunPlayerHost(int, char**, RunPlayer run) {
    try {
        // Returning from SDL_main leaves UIKit running without a visible window.
        // Tear down one complete session before showing the launcher again.
        for (;;) @autoreleasepool {
            IOSPlayerHost host;
            WaitForActiveScene();
            host.PrepareResources();
            if (!ShowAppleLauncher(host.locations, (__bridge void *)gameScene)) return 0;
            WaitForActiveScene();
            // UIKit can append launch arguments. Use the private sandbox defaults.
            char name[] = "OpenPAL4";
            char *args[] = {name, nullptr};
            const int result = RunAppleGame(1, args, host, run);
            ((PAL4SceneDelegate *)gameScene.delegate).window = nil;
            if (result || !host.returnToLauncher) return result;
        }
    } catch (const std::exception& error) {
        NSLog(@"OpenPAL4: %s", error.what());
        return 1;
    }
}
}
