#pragma once

// Shared with the host filesystem test. The platform owns RomFS mounting,
// staging + verification, and a same-volume rename that never replaces a file.
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define PAL4_DIR "sdmc:/switch/pal4-vulkan"
#define PAL4_PLAYER PAL4_DIR "/pal4_vulkan.nro"

#ifdef __SWITCH__
#include "player_identity.h"
#else
#include "../../launcher/ports/switch/player_identity.h"
#endif

static bool player_directory(const char *path) {
    if (!mkdir(path, 0777)) return true;
    struct stat info;
    return errno == EEXIST && !stat(path, &info) && S_ISDIR(info.st_mode);
}

typedef bool (*PlayerStage)(const char *);
typedef bool (*PlayerMove)(const char *, const char *);

static bool install_player(uint64_t bundled, PlayerStage stage, PlayerMove move) {
    uint64_t installed = 0;
    int fd = open(PAL4_PLAYER, O_RDONLY);
    bool upgrade = fd >= 0;
    if (upgrade) {
        bool valid = inspect_player(fd, &installed);
        close(fd);
        if (!valid) return false;
        if (installed >= bundled) return true;
    } else if (errno != ENOENT || !player_directory("sdmc:/switch") || !player_directory(PAL4_DIR)) {
        return false;
    }

    char backup[sizeof PAL4_PLAYER ".previous.999"];
    if (upgrade) {
        // Same convention as the in-game updater. Do not reuse any backup.
        for (unsigned i = 0; ; ++i) {
            if (i == 1000) return false;
            snprintf(backup, sizeof backup, PAL4_PLAYER ".previous.%u", i);
            struct stat info;
            if (stat(backup, &info) == 0) continue;
            if (errno != ENOENT) return false;
            break;
        }
    }
    const char *temp = PAL4_PLAYER ".home-installing";
    if (!stage(temp)) return false;
    // All SD writes, flush and readback finish before touching the old NRO.
    if (upgrade && !move(PAL4_PLAYER, backup)) return false;
    if (move(temp, PAL4_PLAYER)) return true;
    if (upgrade) move(backup, PAL4_PLAYER);
    return false;
}
