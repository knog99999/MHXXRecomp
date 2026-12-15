// The Settings menu in the macOS menu bar (plat_menu_init, from runtime/ui.c once the window exists): the settings
// file (in TextEdit) and the folders the game keeps its files in (the settings folder is the game's home: mods/,
// cheats/, log.txt, caches). The settings themselves are changed in the game's own menu (F1, or Minus + Plus).
#import <Cocoa/Cocoa.h>

#include <SDL3/SDL_events.h>
#include <limits.h>
#include <signal.h>
#include <spawn.h>
#include <unistd.h>

#include "../config.h"
#include "../app_actions.h"
#include "../platform.h"
#include "darwin_ui.h"

extern const char *g_save_dir;  // (runtime/main.c)

@interface MHXXSettingsMenu : NSObject
@end

static MHXXSettingsMenu *g_menu_target;
static char g_home[PATH_MAX];  // the game's home folder (plat_standalone made it the current folder)

// This screen's size in pixels, below the camera housing where it has one (full screen windows stay below it).
const char *plat_screen_size(void) {
    static char buf[32];
    NSScreen *sc = NSScreen.mainScreen;
    if (!sc) return NULL;
    CGFloat h = sc.frame.size.height;
    if (@available(macOS 12.0, *)) h -= sc.safeAreaInsets.top;
    CGFloat k = sc.backingScaleFactor;
    snprintf(buf, sizeof buf, "%ldx%ld", lround(sc.frame.size.width * k) & ~1L, lround(h * k) & ~1L);
    return buf;
}

const char *plat_home(void) { return g_home; }

bool plat_restart_game(void) {
    // A shell waits for this process to end, then starts the game again: the app through LaunchServices, a bare
    // executable directly (with this environment). The caller then quits (runtime/ui.c, ui_request_action).
    char exe[PATH_MAX], pid_s[16];
    if (!plat_exe_path(exe, sizeof exe)) return false;
    char *app = strstr(exe, ".app/Contents/MacOS/");
    if (app) app[4] = 0;
    snprintf(pid_s, sizeof pid_s, "%d", (int)getpid());
    const char *cmd = app ? "while kill -0 \"$1\" 2>/dev/null; do sleep 0.2; done; exec open -n \"$2\""
                          : "while kill -0 \"$1\" 2>/dev/null; do sleep 0.2; done; exec \"$2\"";
    extern char **environ;
    char *argv[] = {(char *)"/bin/sh", (char *)"-c", (char *)cmd, (char *)"sh", pid_s, exe, NULL};
    pid_t pid;
    return posix_spawn(&pid, "/bin/sh", NULL, NULL, argv, environ) == 0;
}

@implementation MHXXSettingsMenu

static void open_path(NSString *path, bool create) {
    if (create) [NSFileManager.defaultManager createDirectoryAtPath:path withIntermediateDirectories:YES attributes:nil error:nil];
    [NSWorkspace.sharedWorkspace openURL:[NSURL fileURLWithPath:path]];
}
void plat_open_home(void) { open_path(str(g_home), false); }
- (void)openHome:(id)sender { (void)sender; plat_open_home(); }
- (void)openMods:(id)sender { (void)sender; open_path([str(g_home) stringByAppendingPathComponent:@"mods"], true); }
- (void)openCheats:(id)sender { (void)sender; open_path([str(g_home) stringByAppendingPathComponent:@"cheats"], true); }
- (void)openSaves:(id)sender { (void)sender; open_path(str(g_save_dir), true); }
- (void)cloudSaves:(id)sender { (void)sender; ui_request_import(8); }
- (void)showLog:(id)sender {
    (void)sender;
    NSString *log = [str(g_home) stringByAppendingPathComponent:@"log.txt"];
    [NSWorkspace.sharedWorkspace selectFile:log inFileViewerRootedAtPath:@""];
}
- (void)editSettings:(id)sender { (void)sender; plat_edit_settings(); }
@end

void plat_edit_settings(void) {
    char path[PATH_MAX];
    config_path(path, sizeof path);
    NSURL *file = [NSURL fileURLWithPath:str(path) relativeToURL:[NSURL fileURLWithPath:str(g_home) isDirectory:YES]];
    NSURL *editor = [NSWorkspace.sharedWorkspace URLForApplicationWithBundleIdentifier:@"com.apple.TextEdit"];
    if (editor)  // (a .ini has no app of its own on a fresh Mac)
        [NSWorkspace.sharedWorkspace openURLs:@[ file ] withApplicationAtURL:editor
                                configuration:[NSWorkspaceOpenConfiguration configuration] completionHandler:nil];
    else
        [NSWorkspace.sharedWorkspace openURL:file];
}

static NSMenuItem *action_item(NSString *title, SEL action, NSString *key) {
    NSMenuItem *it = [[NSMenuItem alloc] initWithTitle:title action:action keyEquivalent:key ? key : @""];
    it.target = g_menu_target;
    return it;
}

void plat_menu_init(void) {
    @autoreleasepool {
        if (!getcwd(g_home, sizeof g_home)) g_home[0] = 0;
        g_menu_target = [MHXXSettingsMenu new];
        NSMenu *bar = NSApp.mainMenu;
        if (!bar) return;
        NSMenu *menu = [[NSMenu alloc] initWithTitle:@"Settings"];
        [menu addItem:action_item(@"Edit Settings File…", @selector(editSettings:), @",")];
        [menu addItem:action_item(@"iCloud 세이브…", @selector(cloudSaves:), nil)];
        [menu addItem:NSMenuItem.separatorItem];
        [menu addItem:action_item(@"Open Settings Folder", @selector(openHome:), nil)];
        [menu addItem:action_item(@"Open Mods Folder", @selector(openMods:), nil)];
        [menu addItem:action_item(@"Open Cheats Folder", @selector(openCheats:), nil)];
        [menu addItem:action_item(@"Open Saves Folder", @selector(openSaves:), nil)];
        [menu addItem:action_item(@"Show Log in Finder", @selector(showLog:), nil)];
        NSMenuItem *top = [[NSMenuItem alloc] initWithTitle:@"Settings" action:nil keyEquivalent:@""];
        top.submenu = menu;
        NSInteger at = bar.numberOfItems > 1 ? 1 : bar.numberOfItems;  // (after the app menu)
        [bar insertItem:top atIndex:at];
    }
}
