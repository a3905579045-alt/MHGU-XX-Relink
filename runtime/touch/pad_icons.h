#pragma once
#include <SDL3/SDL.h>

namespace touch {
SDL_Surface *load_pad_icon(const char *path);  // Caller owns the surface; null for missing or invalid artwork.
bool import_pad_icon(const char *source, const char *destination);
void fit_pad_icon(float &x, float &y, int width, int height);

#ifdef __ANDROID__
enum class IconEdit { Idle, Picking, Saved, Failed };
IconEdit icon_edit_status();
void pick_pad_icon(size_t control);
void restore_pad_icon(size_t control);
SDL_Surface *load_custom_pad_icon(int action);
#endif
}
