#include "pad_preferences.h"

#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>

namespace touch {
namespace {
constexpr char version[] = "MHGU-touch-2";
bool valid(Placement p) {
    return p.x >= 0 && p.x <= 1 && p.y >= 0 && p.y <= 1 && p.scale >= min_scale && p.scale <= max_scale;
}
}

PadPreferences load_pad_preferences(const char *path) {
    SDL_IOStream *file = SDL_IOFromFile(path, "rb");
    if (!file) return {};
    char bytes[2048];
    Sint64 length = SDL_GetIOSize(file);
    bool read = length > 0 && length <= (Sint64)sizeof bytes && SDL_ReadIO(file, bytes, (size_t)length) == (size_t)length;
    SDL_CloseIO(file);
    if (!read) return {};
    std::istringstream in(std::string(bytes, (size_t)length));
    in.imbue(std::locale::classic());
    PadPreferences prefs;
    std::string header;
    if (!(in >> header >> prefs.flags) || (header != version && header != "MHGU-touch-1") ||
        (prefs.flags & ~(HideDpad | HideLook | FloatMove))) return {};
    // v1 used the same bits for both sticks; start with fixed movement and the right stick hidden.
    if (header != version) prefs.flags = (prefs.flags & HideDpad) | HideLook;
    // Action IDs stay the same even in builds with some controls disabled.
    while (!(in >> std::ws).eof()) {
        Placement p{};
        int action;
        if (!(in >> action >> p.x >> p.y >> p.scale) || !valid(p)) return {};
        size_t i = index_of(action);
        if (i == count || prefs.layout[i].scale) return {};
        prefs.layout[i] = p;
    }
    return prefs;
}

bool save_pad_preferences(const char *path, const PadPreferences &prefs) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << version << ' ' << prefs.flags << '\n' << std::setprecision(std::numeric_limits<float>::max_digits10);
    for (size_t i = 0; i < count; ++i) {
        const auto p = prefs.layout[i];
        if (!p.scale) continue;
        if (!valid(p)) return false;
        out << controls[i].action << ' ' << p.x << ' ' << p.y << ' ' << p.scale << '\n';
    }
    auto bytes = out.str();
    std::string temp = std::string(path) + ".tmp";
    if (SDL_SaveFile(temp.c_str(), bytes.data(), bytes.size()) && SDL_RenamePath(temp.c_str(), path)) return true;
    SDL_RemovePath(temp.c_str());
    return false;
}
}
