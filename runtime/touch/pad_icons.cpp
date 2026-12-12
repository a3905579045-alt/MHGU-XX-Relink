#include "pad_icons.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>
#include <zlib.h>
#ifdef __ANDROID__
#include <atomic>
#include <memory>
#include "pad_geometry.h"
#endif

namespace touch {
namespace {
constexpr size_t png_limit = 2 * 1024 * 1024;
constexpr Uint32 edge_limit = 512;
using Bytes = std::vector<Uint8>;

Bytes read_icon(const char *path) {
    SDL_IOStream *io = SDL_IOFromFile(path, "rb");
    if (!io) return {};
    // A document provider can return a pipe without a size or seek support.
    Bytes bytes(png_limit + 1);
    size_t total = 0;
    while (total < bytes.size()) {
        size_t n = SDL_ReadIO(io, bytes.data() + total, bytes.size() - total);
        total += n;
        if (!n || SDL_GetIOStatus(io) != SDL_IO_STATUS_READY) break;
    }
    bool ok = total <= png_limit && SDL_GetIOStatus(io) == SDL_IO_STATUS_EOF;
    SDL_CloseIO(io);
    if (!ok) return {};
    bytes.resize(total);
    return bytes;
}
Uint32 be32(const Uint8 *p) {
    Uint32 n;
    std::memcpy(&n, p, sizeof n);
    return SDL_Swap32BE(n);
}
bool bounded_png(const Bytes &bytes) {
    constexpr Uint8 header[] = {137, 'P', 'N', 'G', 13, 10, 26, 10, 0, 0, 0, 13, 'I', 'H', 'D', 'R'};
    if (bytes.size() < 33 || std::memcmp(bytes.data(), header, sizeof header)) return false;
    Uint32 w = be32(bytes.data() + 16), h = be32(bytes.data() + 20);
    if (!w || !h || w > edge_limit || h > edge_limit) return false;
    Bytes idat;
    for (size_t pos = 8; bytes.size() - pos >= 12;) {
        const Uint8 *chunk = bytes.data() + pos;
        size_t size = be32(chunk);
        if (size > bytes.size() - pos - 12 || crc32(0, chunk + 4, size + 4) != be32(chunk + 8 + size)) return false;
        pos += size + 12;
        if (!std::memcmp(chunk + 4, "CgBI", 4)) return false;
        if (!std::memcmp(chunk + 4, "IDAT", 4)) idat.insert(idat.end(), chunk + 8, chunk + 8 + size);
        if (!std::memcmp(chunk + 4, "IEND", 4)) {
            if (size || pos != bytes.size() || idat.empty()) return false;
            // SDL's PNG decoder can grow its inflate buffer; bound it even for a small, dishonest IHDR.
            Bytes filtered(w * h * 8 + h * 7);  // 16-bit RGBA and at most seven passes of filter bytes.
            uLongf length = filtered.size();
            return uncompress(filtered.data(), &length, idat.data(), idat.size()) == Z_OK;
        }
    }
    return false;
}
SDL_Surface *decode(const Bytes &bytes) {
    if (!bounded_png(bytes)) return nullptr;
    if (SDL_IOStream *io = SDL_IOFromConstMem(bytes.data(), bytes.size())) return SDL_LoadPNG_IO(io, true);
    return nullptr;
}
}

SDL_Surface *load_pad_icon(const char *path) { return decode(read_icon(path)); }
bool import_pad_icon(const char *source, const char *destination) {
    Bytes bytes = read_icon(source);
    SDL_Surface *image = decode(bytes);
    if (!image) return false;
    SDL_DestroySurface(image);
    std::string temp = std::string(destination) + ".tmp";
    if (SDL_SaveFile(temp.c_str(), bytes.data(), bytes.size()) && SDL_RenamePath(temp.c_str(), destination)) return true;
    SDL_RemovePath(temp.c_str());
    return false;
}
void fit_pad_icon(float &x, float &y, int width, int height) {
    x *= std::min(1.f, float(width) / height);
    y *= std::min(1.f, float(height) / width);
}

#ifdef __ANDROID__
namespace {
std::atomic<IconEdit> status{IconEdit::Idle};
const std::string &icon_dir() {
    static const std::string dir = []() -> std::string {
        if (const char *base = SDL_GetAndroidInternalStoragePath()) return std::string(base) + "/touch-icons";
        return {};
    }();
    return dir;
}
std::string icon_path(int action) {
    return icon_dir().empty() ? std::string{} : icon_dir() + "/" + std::to_string(action) + ".png";
}
struct PickedIcon { int action; std::string source; };
void SDLCALL copy_icon(void *data) {
    std::unique_ptr<PickedIcon> result(static_cast<PickedIcon *>(data));
    std::string path = icon_path(result->action);
    bool saved = !path.empty() && SDL_CreateDirectory(icon_dir().c_str()) && import_pad_icon(result->source.c_str(), path.c_str());
    status = saved ? IconEdit::Saved : IconEdit::Failed;
}
void SDLCALL dialog_result(void *data, const char *const *files, int) {
    if (!files || !*files) {
        status = files ? IconEdit::Idle : IconEdit::Failed;
        return;
    }
    // A provider may block on I/O: copy outside Android's Activity thread.
    auto *result = new PickedIcon{static_cast<const Control *>(data)->action, *files};
    if (!SDL_RunOnMainThread(copy_icon, result, false)) {
        delete result;
        status = IconEdit::Failed;
    }
}
void SDLCALL open_icon_picker(void *data) {
    static const SDL_DialogFileFilter filter = {"PNG", "png"};
    SDL_ShowOpenFileDialog(dialog_result, data, nullptr, &filter, 1, nullptr, false);
}
}

IconEdit icon_edit_status() { return status.load(); }
void pick_pad_icon(size_t control) {
    if (control >= count || status.exchange(IconEdit::Picking) == IconEdit::Picking) return;
    if (!SDL_RunOnMainThread(open_icon_picker, const_cast<Control *>(&controls[control]), false)) status = IconEdit::Failed;
}
void restore_pad_icon(size_t control) {
    if (control >= count || status == IconEdit::Picking) return;
    std::string path = icon_path(controls[control].action);
    status = !path.empty() && SDL_RemovePath(path.c_str()) ? IconEdit::Saved : IconEdit::Failed;
}
SDL_Surface *load_custom_pad_icon(int action) {
    std::string path = icon_path(action);
    return path.empty() ? nullptr : load_pad_icon(path.c_str());
}
#endif
}
