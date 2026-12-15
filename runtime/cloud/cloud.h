#pragma once
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
struct SDL_Window;
bool cloud_start(struct SDL_Window *window, const char *save_dir);
void cloud_commit(void);
const char *cloud_notice(void);
void cloud_panel(void);
#ifdef __cplusplus
}
#endif
