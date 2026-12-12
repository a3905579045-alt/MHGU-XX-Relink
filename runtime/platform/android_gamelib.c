// External storage is not executable: stage the game library in the app's private files directory.
#include "android_files.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <SDL3/SDL.h>

bool android_gamelib_stage(const char *source, const char *dest, char *why, size_t why_size) {
    char part[1200];
    if (snprintf(part, sizeof part, "%s.part", dest) >= (int)sizeof part) {
        snprintf(why, why_size, "Game library path is too long");
        return false;
    }
    SDL_IOStream *in = NULL, *out = NULL;
    unsigned char header[64], buffer[65536];
    Sint64 total = 0;
    in = SDL_IOFromFile(source, "rb");
    if (!in) goto fail;
    Sint64 size = SDL_GetIOSize(in);
#ifdef __aarch64__
    const unsigned machine = 183;
#else
    const unsigned machine = 62;
#endif
    if (size < (Sint64)sizeof header || SDL_ReadIO(in, header, sizeof header) != sizeof header ||
        memcmp(header, "\x7f" "ELF", 4) || header[4] != 2 || header[5] != 1 ||
        header[16] != 3 || header[17] || (header[18] | (unsigned)header[19] << 8) != machine) {
        SDL_SetError("Not a complete ELF64 shared library for this device's architecture");
        goto fail;
    }
    if (SDL_SeekIO(in, 0, SDL_IO_SEEK_SET) < 0) goto fail;
    SDL_RemovePath(part);
    out = SDL_IOFromFile(part, "wb");
    if (!out) goto fail;
#ifndef _WIN32
    // Keep the open writer, but make the file read-only before writing executable code.
    if (chmod(part, 0400)) { SDL_SetError("chmod: %s", strerror(errno)); goto fail; }
#endif
    for (;;) {
        size_t n = SDL_ReadIO(in, buffer, sizeof buffer);
        if (n && SDL_WriteIO(out, buffer, n) != n) goto fail;
        total += (Sint64)n;
        if (!n) {
            if (SDL_GetIOStatus(in) != SDL_IO_STATUS_EOF) goto fail;
            break;
        }
    }
    if (total != size) { SDL_SetError("Game library changed during the copy"); goto fail; }
    if (!SDL_FlushIO(out)) goto fail;
    bool closed = SDL_CloseIO(out);
    out = NULL;
    if (!closed) goto fail;
    closed = SDL_CloseIO(in);
    in = NULL;
    if (!closed || !SDL_RenamePath(part, dest)) goto fail;
    if (why_size) why[0] = 0;
    return true;
fail:
    snprintf(why, why_size, "Can't stage game library %s: %s", source, SDL_GetError());
    if (out) SDL_CloseIO(out);
    if (in) SDL_CloseIO(in);
    SDL_RemovePath(part);
    return false;
}
