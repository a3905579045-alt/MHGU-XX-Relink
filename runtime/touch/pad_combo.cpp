#include "pad_combo.h"

#include <mutex>
#include <string_view>
#include <utility>

namespace touch {
namespace {
constexpr size_t legacy_count = 3;
constexpr size_t record_size = 2 + combo_name_limit + 1;  // Little-endian mask, then NUL-padded name.
std::mutex mutex;
bool valid_name(std::string_view name) {
    if (name.size() > combo_name_limit) return false;
    const char *p = name.data();
    size_t left = name.size();
    while (left) {
        const size_t before = left;
        Uint32 cp = SDL_StepUTF8(&p, &left);
        if (cp < 0x20 || (cp >= 0x7f && cp <= 0x9f) || cp == 0x2028 || cp == 0x2029 ||
            (cp == SDL_INVALID_UNICODE_CODEPOINT && before - left != 3)) return false;
    }
    return true;
}
std::string storage_path(const char *name) {
#ifdef __ANDROID__
    if (const char *dir = SDL_GetAndroidInternalStoragePath()) return std::string(dir) + "/" + name;
#else
    (void)name;
#endif
    return {};
}
const std::string &path() {
    static const std::string file = storage_path("virtual-combos-v2.bin");
    return file;
}
Combos &current() {
    static Combos combos = path().empty() ? Combos{} : load_pad_combos(path().c_str(), storage_path("virtual-combos-v1.bin").c_str());
    return combos;
}
bool commit(Combos next) {
#ifdef __ANDROID__
    if (path().empty() || !save_pad_combos(path().c_str(), next)) return false;
#endif
    current() = std::move(next);
    return true;
}
}

Combos load_pad_combos(const char *file, const char *legacy) {
    SDL_IOStream *io = SDL_IOFromFile(file, "rb");
    const bool old = !io && legacy;
    if (old) io = SDL_IOFromFile(legacy, "rb");
    if (!io) return {};
    Uint8 bytes[combo_count * record_size];
    const size_t width = old ? 2 : record_size, slots = old ? legacy_count : combo_count;
    const size_t size = width * slots;
    bool ok = SDL_GetIOSize(io) == (Sint64)size && SDL_ReadIO(io, bytes, size) == size;
    SDL_CloseIO(io);
    if (!ok) return {};
    Combos combos{};
    for (size_t i = 0; i < slots; ++i) {
        const Uint8 *row = bytes + i * width;
        Uint16 mask = row[0] | (row[1] << 8);
        if (valid_combo(mask)) combos[i].mask = mask;
        if (!old) {
            const char *begin = reinterpret_cast<const char *>(row + 2);
            const char *end = std::find(begin, begin + combo_name_limit + 1, '\0');
            std::string_view name(begin, end - begin);
            if (valid_name(name)) combos[i].name = name;
        }
    }
    return combos;
}

bool save_pad_combos(const char *file, const Combos &combos) {
    Uint8 bytes[combo_count * record_size]{};
    for (size_t i = 0; i < combos.size(); ++i) {
        const auto &[mask, name] = combos[i];
        if ((mask && !valid_combo(mask)) || !valid_name(name)) return false;
        Uint8 *row = bytes + i * record_size;
        row[0] = mask & 0xff;
        row[1] = mask >> 8;
        SDL_memcpy(row + 2, name.data(), name.size());
    }
    std::string temp = std::string(file) + ".tmp";
    if (SDL_SaveFile(temp.c_str(), bytes, sizeof bytes) && SDL_RenamePath(temp.c_str(), file)) return true;
    SDL_RemovePath(temp.c_str());
    return false;
}

Uint16 combo_mask(int action) {
    if (!is_combo(action)) return 0;
    std::lock_guard<std::mutex> guard(mutex);
    return current()[Combo1 - action].mask;
}
std::string combo_name(int action) {
    if (!is_combo(action)) return {};
    std::lock_guard<std::mutex> guard(mutex);
    const auto &name = current()[Combo1 - action].name;
    return name.empty() ? controls[index_of(action)].label : name;
}
bool set_combo_mask(int action, Uint16 mask) {
    if (!is_combo(action) || (mask && !valid_combo(mask))) return false;
    std::lock_guard<std::mutex> guard(mutex);
    Combos next = current();
    next[Combo1 - action].mask = mask;
    return commit(std::move(next));
}
bool set_combo_name(int action, const std::string &name) {
    if (!is_combo(action) || !valid_name(name)) return false;
    std::lock_guard<std::mutex> guard(mutex);
    Combos next = current();
    next[Combo1 - action].name = name.find_first_not_of(' ') == std::string::npos ? "" : name;
    return commit(std::move(next));
}
}
