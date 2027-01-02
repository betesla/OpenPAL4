#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

// Shared by SD OTA and HOME. Checks release metadata, not authenticity.
// On success version = (major * 1000000 + minor) * 1000000 + patch.
// inspect_player borrows an open, seekable descriptor and changes its offset.
static inline bool player_version(const char text[16], uint64_t *value) {
    const char *end = (const char *)memchr(text, 0, 16);
    if (!end) return false;
    uint64_t version = 0;
    for (int part = 0; part < 3; ++part) {
        const char *start = text;
        unsigned number = 0;
        while (text < end && *text >= '0' && *text <= '9') {
            if (text - start == 6) return false;
            number = number * 10 + (*text++ - '0');
        }
        if (text == start || (*start == '0' && text - start > 1)) return false;
        version = version * 1000000 + number;
        if (part < 2 && (text == end || *text++ != '.')) return false;
    }
    *value = version;
    return text == end;
}

static inline bool player_read(int fd, off_t offset, void *data, size_t bytes) {
    return lseek(fd, offset, SEEK_SET) == offset && read(fd, data, bytes) == (ssize_t)bytes;
}

// NRO/ASET are little endian. Identify a standard release, not HOME, QA,
// developer builds, unrelated files or partially copied updates.
static inline bool inspect_player(int fd, uint64_t *version) {
    const off_t size = lseek(fd, 0, SEEK_END);
    uint32_t nro[32];
    uint64_t aset[7];
    if (size < 0x80 || !player_read(fd, 0, nro, sizeof nro) || nro[8] || nro[9] < sizeof nro ||
        memcmp(nro + 4, "NRO0", 4) || nro[6] < sizeof nro || nro[6] > size)
        return false;
    for (int i = 8; i < 14; i += 2)
        if (nro[i] >= nro[6] || nro[i+1] > nro[6] - nro[i]) return false;
    if (!player_read(fd, nro[6], aset, sizeof aset) || memcmp(aset, "ASET", 4))
        return false;
    uint64_t remaining = size - nro[6];
    if (aset[3] < sizeof aset || aset[4] != 0x4000 || !aset[6] ||
        aset[5] > remaining || aset[6] > remaining - aset[5] ||
        aset[3] > aset[5] || aset[4] > aset[5] - aset[3]) return false;
    off_t nacp = nro[6] + aset[3];
    char name[sizeof "PAL4 Vulkan"], author[sizeof "OpenPAL4"], display[16];
    return player_read(fd, nacp, name, sizeof name) && !memcmp(name, "PAL4 Vulkan", sizeof name)
        && player_read(fd, nacp + 0x200, author, sizeof author) && !memcmp(author, "OpenPAL4", sizeof author)
        && player_read(fd, nacp + 0x3060, display, sizeof display) && player_version(display, version);
}
