// Android: the app's files folder (runtime/platform/android.c; the settings' Android tab shows it), the device's
// temperatures (the FPS counter's)
#pragma once
#include <stdbool.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
const char *android_home(void);                   // the files folder in use (the working directory)
const char *android_files_folder(void);           // the one the player chose, "" when it is the app's own
const char *android_files_folder_problem(void);   // why a chosen one isn't used now, or ""
// Copy an external ELF into private storage, replacing the previous copy only after a complete write.
bool android_gamelib_stage(const char *source, const char *dest, char *why, size_t why_size);
// [Performance] ShowTemperature (also in runtime/platform/android.c): the battery's temperature in tenths of a degree
// C, INT_MIN while not known. Read on a thread of its own, started at the first call.
int android_temperature(void);
#ifdef __cplusplus
}
#endif
