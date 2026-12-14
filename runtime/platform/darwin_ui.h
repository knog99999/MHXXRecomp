// The macOS menu bar's actions (runtime/platform/darwin_menu.m).
#pragma once

#ifdef __OBJC__
#import <Foundation/Foundation.h>
static inline NSString *str(const char *s) { return [NSString stringWithUTF8String:s ? s : ""]; }
#endif

void plat_edit_settings(void);      // the settings file in TextEdit
void plat_open_home(void);          // the settings folder (the game's home: mods/, cheats/, log.txt...) in Finder
const char *plat_home(void);        // that folder
const char *plat_screen_size(void); // this screen's size in pixels below the notch, "WxH" (NULL: unknown)
