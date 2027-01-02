#pragma once
#import <Foundation/Foundation.h>

namespace pal4::macos {
enum class UpdateResult { relaunched, manual, invalid, rolledBack, recovery };

// Only called after the launcher's official-channel size and SHA-256 checks.
// Completion runs on the main queue; recovery returns the old application.
void InstallUpdate(NSURL *zip, NSDictionary *asset, void (^done)(UpdateResult, NSURL *));

namespace detail {
// The installer tests use a private directory and never launch either bundle.
bool StageBundle(NSURL *zip, NSURL *emptyDirectory, NSDictionary *asset, NSString *channel);
bool ExchangeBundles(NSURL *installed, NSURL *staged);
}
}
