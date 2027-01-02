#pragma once

// Included in the build copy of nx-hbloader main.c, before loadNro().
#include "install.h"
#include "payload.h"

static unsigned install_step = 405;
static Result install_result;
static bool player_started;

// The NRO returned to its host, not to HOME. A bare svcExitProcess here
// looks like a crashed title. Ask libnx to complete the NSO applet exit
// protocol only on the terminal path, never during an OTA NextLoad.
static void NX_NORETURN exit_to_home(void) {
    extern u32 __nx_applet_type;
    __nx_applet_type = AppletType_SystemApplication;
    if (R_SUCCEEDED(smInitialize()) && R_SUCCEEDED(appletInitialize())) {
        appletExit();
        LoaderReturnFn finish = envGetExitFuncPtr();
        if (finish) finish(0);
    }
    svcExitProcess();
    __builtin_unreachable();
}

static bool move_player(const char *from, const char *to) {
    // Pass full-sized FS IPC buffers, including for the stack-local backup name.
    // Native FS refuses to clobber a destination that appeared after stat().
    if (install_step < 420) install_step = 420;
    else if (install_step == 420 && !install_result) install_step = 421;
    char src[FS_MAX_PATH] = {0}, dst[FS_MAX_PATH] = {0};
    strcpy(src, from + 5);
    strcpy(dst, to + 5);
    FsFileSystem *sd = fsdevGetDeviceFileSystem("sdmc");
    if (!sd) return false;
    Result rc = fsFsRenameFile(sd, src, dst);
    if (R_FAILED(rc)) install_result = rc;
    return R_SUCCEEDED(rc);
}

static bool copy_player(const char *temp, size_t chunk) {
    install_step = 407;
    int input = open("seed:/player.nro", O_RDONLY);
    if (input < 0) return false;
    // Only clean up the bootstrap's private staging file, never the live NRO.
    install_step = 408;
    bool ok = unlink(temp) == 0 || errno == ENOENT;
    int output = ok ? open(temp, O_WRONLY | O_CREAT | O_EXCL, 0600) : -1;
    ok = output >= 0;
    if (ok) {
        install_step = 409;
        ok = ftruncate(output, payload_size) == 0;
        for (size_t off = 0; ok && off < payload_size; off += chunk) {
            size_t n = payload_size - off < chunk ? payload_size - off : chunk;
            install_step = 410;
            ok = read(input, g_heapAddr, n) == (ssize_t)n;
            if (ok) {
                install_step = 411;
                ok = write(output, g_heapAddr, n) == (ssize_t)n;
            }
        }
        if (ok) {
            install_step = 412;
            ok = fsync(output) == 0;
        }
        if (close(output)) ok = false;
    }
    close(input);
    return ok;
}

static bool stage_player(const char *temp) {
    // Only use the future NRO heap as a buffer before mapping the player.
    const size_t chunk = 256 * 1024;
    install_step = 406;
    if (g_heapSize < chunk) return false;
    install_result = romfsMountFromCurrentProcess("seed");
    if (R_FAILED(install_result)) return false;
    bool copied = copy_player(temp, chunk);
    install_result = romfsUnmount("seed");
    if (!copied) return false;
    install_step = 413;
    if (R_FAILED(install_result)) return false;
    install_step = 414;
    int fd = open(temp, O_RDONLY);
    if (fd < 0) return false;
    Sha256Context sha;
    sha256ContextCreate(&sha);
    install_step = 415;
    bool ok = lseek(fd, 0, SEEK_END) == (off_t)payload_size && lseek(fd, 0, SEEK_SET) == 0;
    for (size_t off = 0; ok && off < payload_size; off += chunk) {
        size_t n = payload_size - off < chunk ? payload_size - off : chunk;
        ok = read(fd, g_heapAddr, n) == (ssize_t)n;
        if (ok) sha256ContextUpdate(&sha, g_heapAddr, n);
    }
    close(fd);
    if (!ok) return false;
    install_step = 416;
    unsigned char digest[32];
    sha256ContextGetHash(&sha, digest);
    return memcmp(digest, payload_hash, sizeof digest) == 0;
}

static bool bootstrap_player(void) {
    if (player_started) return true; // Do not intercept NextLoadPath.
    if (!install_player(payload_version, stage_player, move_player)) {
        int err = errno;
        int fd = open(PAL4_DIR "/home-error.log", O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (fd >= 0) {
            char line[100];
            int n = snprintf(line, sizeof line, "step=%u result=%08x errno=%d\n", install_step, install_result, err);
            if (n > 0 && n < (int)sizeof line) write(fd, line, n);
            close(fd);
        }
        return false;
    }
    player_started = true;
    return true;
}
