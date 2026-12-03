// Shared helpers for the cactus harnesses: stage the fuzz input as a file in $TMPDIR, since the
// engine's public loaders (graph, image, index) take paths.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>
#include <sys/stat.h>

static inline std::string fuzz_tmpdir() {
    const char* t = getenv("TMPDIR");
    return (t && *t) ? t : "/tmp";
}

static inline bool fuzz_write_all(int fd, const uint8_t* d, size_t n) {
    while (n) {
        ssize_t w = write(fd, d, n);
        if (w <= 0) return false;
        d += w; n -= (size_t)w;
    }
    return true;
}

// Writes data to a fresh temp file with the given suffix; returns its path ("" on failure).
static inline std::string fuzz_write_temp(const uint8_t* d, size_t n, const char* suffix) {
    std::string tmpl = fuzz_tmpdir() + "/cactus_fuzz_XXXXXX" + suffix;
    int fd = mkstemps(&tmpl[0], (int)std::char_traits<char>::length(suffix));
    if (fd < 0) return "";
    bool ok = fuzz_write_all(fd, d, n);
    close(fd);
    if (!ok) { unlink(tmpl.c_str()); return ""; }
    return tmpl;
}
