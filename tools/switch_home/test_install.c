// Host only. Run in a fresh temporary Linux directory (see README).
#include "install.h"
#include <assert.h>

static unsigned stages;
static bool fail_stage, fail_publish;

static void fixture(const char *path, const char *version) {
    uint32_t nro[32] = {0};
    memcpy(nro + 4, "NRO0", 4);
    nro[6] = nro[9] = sizeof nro;
    uint64_t aset[7] = {0, 0, 0, 56, 0x4000, 56 + 0x4000, 1};
    memcpy(aset, "ASET", 4);
    char data[0x4001] = "PAL4 Vulkan";
    strcpy(data + 512, "OpenPAL4");
    strcpy(data + 0x3060, version);
    FILE *f = fopen(path, "wb");
    assert(f && fwrite(nro, sizeof nro, 1, f) == 1);
    assert(fwrite(aset, sizeof aset, 1, f) == 1);
    assert(fwrite(data, sizeof data, 1, f) == 1 && !fclose(f));
}

static bool stage(const char *temp) {
    ++stages;
    fixture(temp, "0.1.6");
    return !fail_stage;
}

static bool move(const char *from, const char *to) {
    if (fail_publish && strstr(from, ".home-installing")) return false;
    return access(to, F_OK) && rename(from, to) == 0;
}

static uint64_t version(const char *path) {
    int fd = open(path, O_RDONLY);
    uint64_t result;
    assert(fd >= 0 && inspect_player(fd, &result));
    close(fd);
    return result;
}

int main(void) {
    const uint64_t bundled = 1000006;
    assert(!mkdir("sdmc:", 0700)); // Never reuse an existing directory.
    assert(install_player(bundled, stage, move));
    assert(version(PAL4_PLAYER) == bundled);
    assert(install_player(bundled, stage, move) && stages == 1);
    fixture(PAL4_PLAYER, "0.1.10");
    assert(install_player(bundled, stage, move) && stages == 1);
    assert(version(PAL4_PLAYER) == 1000010);
    fixture(PAL4_PLAYER, "0.1.05");
    assert(!install_player(bundled, stage, move) && stages == 1);
    fixture(PAL4_PLAYER, "0.1.5");
    int fd = open(PAL4_PLAYER, O_WRONLY);
    assert(fd >= 0 && pwrite(fd, "X", 1, 128+56+512) == 1);
    close(fd);
    assert(!install_player(bundled, stage, move) && stages == 1);
    assert(!truncate(PAL4_PLAYER, 512));
    assert(!install_player(bundled, stage, move) && stages == 1);
    fixture(PAL4_PLAYER, "0.1.5");
    fixture(PAL4_PLAYER ".previous.0", "0.1.4");
    fail_stage = true;
    assert(!install_player(bundled, stage, move));
    assert(version(PAL4_PLAYER) == 1000005);
    fail_stage = false;
    fail_publish = true;
    assert(!install_player(bundled, stage, move));
    assert(version(PAL4_PLAYER) == 1000005);
    fail_publish = false;
    assert(install_player(bundled, stage, move));
    assert(version(PAL4_PLAYER) == bundled);
    assert(version(PAL4_PLAYER ".previous.0") == 1000004);
    assert(version(PAL4_PLAYER ".previous.1") == 1000005);

    // Interruption between backup and publish: next run starts from missing.
    assert(move(PAL4_PLAYER, PAL4_PLAYER ".previous.2"));
    assert(install_player(bundled, stage, move));
    assert(version(PAL4_PLAYER) == bundled);
    assert(version(PAL4_PLAYER ".previous.2") == bundled);
    return 0;
}
