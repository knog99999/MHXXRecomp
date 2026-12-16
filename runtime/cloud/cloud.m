// Local history is committed before returning to the game. Drive runs on its own
// queue. Only startup, before the guest opens its save, can replace game files.
#import "cloud.h"
#import "drive.h"
#include <SDL3/SDL.h>
#include <stdatomic.h>
#ifdef MHXX_IPAD
#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
static NSString *const device = @"iPad";
#else
static NSString *const device = @"Mac";
#endif

extern void rt_log(const char *fmt, ...);
static SDL_Window *window;
static MHHistory *history;
static MHDrive *drive;
static dispatch_queue_t queue;
static atomic_bool enabled;
static atomic_uint generation;
static _Atomic(const char *) status;
static atomic_ullong until;

static NSURL *local(NSString *name) { return [history.base URLByAppendingPathComponent:name]; }
static BOOL exists(NSURL *url) { return [NSFileManager.defaultManager fileExistsAtPath:url.path]; }

static void notice(const char *text) {
    status = text;
    until = SDL_GetTicks() + 5500;
    rt_log("[cloud] %s\n", text);
}
const char *cloud_notice(void) {
    return until && SDL_GetTicks() < until ? atomic_load(&status) : NULL;
}

#ifdef MHXX_IPAD
static UIWindow *nativeWindow(void) {
    return (__bridge UIWindow *)SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, NULL);
}
static void pump(void) {
    @autoreleasepool {
        [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.02]];
    }
}
static void finishDialog(void) {
    Uint64 stop = SDL_GetTicks() + 1800;
    while (nativeWindow().rootViewController.presentedViewController && SDL_GetTicks() < stop) pump();
}

@interface MHFolderPicker : NSObject <UIDocumentPickerDelegate>
@property BOOL done;
@property(strong) NSURL *selected;
@end
@implementation MHFolderPicker
- (void)documentPicker:(UIDocumentPickerViewController *)picker didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls {
    self.selected = urls.firstObject;
    self.done = YES;
}
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController *)picker { self.done = YES; }
@end

static NSURL *selectFolder(void) {
    // SDL may still be transitioning out of its launch view when the game starts.
    UIWindow *gameWindow = nativeWindow();
    Uint64 stop = SDL_GetTicks() + 3000;
    do {
        pump();
    } while ((!gameWindow.rootViewController.view.window || gameWindow.rootViewController.presentedViewController ||
              gameWindow.windowScene.activationState != UISceneActivationStateForegroundActive) && SDL_GetTicks() < stop);
    UIViewController *root = gameWindow.rootViewController;
    if (!root.view.window || root.presentedViewController) {
        rt_log("[cloud] game window not ready for folder selection\n");
        return nil;
    }
    rt_log("[cloud] opening folder picker\n");
    MHFolderPicker *delegate = [MHFolderPicker new];
    UIDocumentPickerViewController *picker = [[UIDocumentPickerViewController alloc]
        initForOpeningContentTypes:@[UTTypeFolder] asCopy:NO];
    picker.delegate = delegate;
    picker.modalPresentationStyle = UIModalPresentationFullScreen;
    [root presentViewController:picker animated:YES completion:nil];
    // Presentation isn't synchronous. The provider may also deliver its security-scoped
    // URL *after* the sheet is gone. Keep the delegate alive through the callback.
    Uint64 missingSince = 0;
    while (!delegate.done) {
        pump();
        if (picker.presentingViewController || root.presentedViewController) missingSince = 0;
        else if (!missingSince) missingSince = SDL_GetTicks();
        else if (SDL_GetTicks() - missingSince > 4000) break;
    }
    finishDialog();
    rt_log("[cloud] picker %s\n", delegate.selected ? "selected" : delegate.done ? "cancelled" : "unavailable");
    return delegate.selected;
}

static NSURL *openFolder(void) {
    NSData *data = [NSData dataWithContentsOfURL:local(@"bookmark")];
    BOOL stale = NO;
    NSURL *url = data ? [NSURL URLByResolvingBookmarkData:data options:NSURLBookmarkResolutionWithoutUI
                          relativeToURL:nil bookmarkDataIsStale:&stale error:nil] : nil;
    BOOL picked = ![url startAccessingSecurityScopedResource];
    if (picked) {
        url = selectFolder();
        if (!url) return nil;
        if (![url startAccessingSecurityScopedResource]) {
            rt_log("[cloud] selected folder denied access\n");
            return nil;
        }
    }
    // Keep the scope open for background uploads until process exit.
    if (![url.lastPathComponent isEqual:@"MHXX Saves"]) {
        [url stopAccessingSecurityScopedResource];
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "iCloud Drive",
            "iCloud Drive 안에 있는 ‘MHXX Saves’ 폴더를 선택해 주세요.", window);
        return nil;
    }
    if (picked || stale) {
        NSError *error;
        NSData *bookmark = [url bookmarkDataWithOptions:NSURLBookmarkCreationMinimalBookmark
                        includingResourceValuesForKeys:nil relativeToURL:nil error:&error];
        if (![bookmark writeToURL:local(@"bookmark") options:NSDataWritingAtomic error:&error]) {
            rt_log("[cloud] bookmark error %s %ld\n", error.domain.UTF8String, (long)error.code);
            [url stopAccessingSecurityScopedResource];
            return nil;
        }
    }
    rt_log("[cloud] folder access via %s\n", picked ? "picker" : "bookmark");
    return url;
}
#else
static void pump(void) { SDL_PumpEvents(); SDL_Delay(10); }
static NSURL *openFolder(void) {
    NSURL *root = [NSURL fileURLWithPath:[NSHomeDirectory() stringByAppendingPathComponent:
        @"Library/Mobile Documents/com~apple~CloudDocs"] isDirectory:YES];
    NSURL *url = [root URLByAppendingPathComponent:@"MHXX Saves" isDirectory:YES];
    NSFileManager *fm = NSFileManager.defaultManager;
    if (![fm isUbiquitousItemAtURL:root] && ![fm isUbiquitousItemAtURL:url]) return nil;
    if (!exists(url) && ![fm createDirectoryAtURL:url withIntermediateDirectories:NO attributes:nil error:nil]) return nil;
    return url;
}
#endif

static int choose(NSString *title, NSString *body, NSArray<NSString *> *labels) {
    SDL_MessageBoxButtonData buttons[8];
    if (labels.count >= SDL_arraysize(buttons)) return -1;
    for (int i = 0; (NSUInteger)i < labels.count; i++)
        buttons[i] = (SDL_MessageBoxButtonData){0, i, labels[i].UTF8String};
    buttons[labels.count] = (SDL_MessageBoxButtonData){SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, -1, "취소"};
    SDL_MessageBoxData dialog = {SDL_MESSAGEBOX_INFORMATION, window, title.UTF8String, body.UTF8String,
                                 (int)labels.count + 1, buttons, NULL};
    int result = -1;
    SDL_ShowMessageBox(&dialog, &result);
#ifdef MHXX_IPAD
    finishDialog();
#endif
    return result;
}

static NSString *label(MHSave *v) {
    NSDateFormatter *f = [NSDateFormatter new];
    f.dateFormat = @"MM/dd HH:mm:ss";
    return [NSString stringWithFormat:@"%@  ·  %@", [f stringFromDate:v.date], v.device];
}

// Each save supersedes outstanding retries. Never let an older upload claim a
// newer one finished or change the live game under a running session.
static void upload(MHDrive *target, unsigned ticket, unsigned attempt) {
    @autoreleasepool {
        if (ticket != generation) return;
        NSArray<MHSave *> *state = history.load;
        MHSave *head = state.firstObject;
        if (!head) return;
        NSArray<MHSave *> *remote = target.read;
        if (ticket != generation) return;
        if (remote) {
            NSArray<MHSave *> *tips = MHTips([state arrayByAddingObjectsFromArray:remote]);
            if (tips.count > 1) {
                notice("두 기기에서 저장됨 · 재시작 후 선택");
                return;
            }
            if (![head.key isEqual:tips.firstObject.key]) {
                notice("새 세이브 있음 · 재시작 후 적용");
                return;
            }
            BOOL ready = [target publish:state known:remote];
            for (MHSave *v in state) if (![target uploaded:v]) ready = NO;
            if (ticket != generation) return;
            if (ready) {
                [target prune:remote keeping:state];
                if (ticket == generation) notice("iCloud 저장 완료");
                return;
            }
        }
        if (attempt == 1) notice("기기에 저장됨 · 동기화 대기");
        int delay = attempt == 0 ? 2 : attempt < 4 ? 6 : 60;
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, delay * NSEC_PER_SEC), queue, ^{
            upload(target, ticket, attempt + 1);
        });
    }
}

static void schedule(void) {
    unsigned ticket = ++generation;
    MHDrive *target;
    @synchronized (history) { target = drive; }
    if (!target) { notice("기기에 저장됨 · iCloud 연결 필요"); return; }
    notice("iCloud에 저장 중");
    dispatch_async(queue, ^{ upload(target, ticket, 0); });
}

void cloud_commit(void) {
    if (!enabled) return;
    @autoreleasepool {
        if ([history record:device]) schedule();
        else notice("기기에 저장됨 · 세이브 파일 확인 필요");
    }
}

static NSArray<MHSave *> *fetch(void) {
    if (!drive) return nil;
    __block NSArray *out;
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    dispatch_async(queue, ^{
        @autoreleasepool {
            for (int i = 0; i < 6; ++i) {
                out = drive.read;
                if (out) break;
                [NSThread sleepForTimeInterval:0.4];
            }
            dispatch_semaphore_signal(done);
        }
    });
    Uint64 stop = SDL_GetTicks() + 4200;
    while (dispatch_semaphore_wait(done, DISPATCH_TIME_NOW)) {
        if (SDL_GetTicks() > stop) return nil;
        pump();
    }
    return out;
}

static BOOL reconcile(NSArray<MHSave *> *localVersions, NSArray<MHSave *> *remote) {
    NSArray<MHSave *> *all = [localVersions arrayByAddingObjectsFromArray:remote ?: @[]];
    NSArray<MHSave *> *tips = MHTips(all);
    MHSave *current = localVersions.firstObject, *winner = tips.firstObject;
    NSURL *request = local(@"restore");
    NSDictionary *restore = [NSDictionary dictionaryWithContentsOfURL:request];
    MHSave *chosen = [MHSave decode:restore[@"version"]];
    if (chosen && (![current.key isEqual:restore[@"from"]] || ![current.key isEqual:winner.key] || tips.count > 1)) {
        if (choose(@"새로 저장한 기록이 있어요", @"예약한 버전을 복원할까요? 취소하면 예약을 해제합니다.",
                   @[label(chosen)]) < 0) chosen = nil;
    }
    if (!chosen && tips.count > 1) {
        NSMutableArray *options = [NSMutableArray array];
        for (MHSave *v in tips) [options addObject:label(v)];
        int pick = choose(@"양쪽에서 진행한 기록이 있어요",
            @"이어 할 세이브를 선택하세요. 취소하면 이 기기에서만 계속합니다.", options);
        if (pick < 0) {
            notice("동기화 보류 · 기기 세이브 사용 중");
            return YES;
        }
        chosen = tips[pick];
    }
    if (chosen) {
        winner = [MHSave snapshot:chosen.pair device:device date:NSDate.date parents:tips];
        if (!winner) return NO;
    }
    if (winner && ![winner.key isEqual:current.key]) {
        if (![history install:MHTimeline(winner, all)]) return NO;
        rt_log("[cloud] applied %s revision before boot\n", winner.device.UTF8String);
    }
    if (exists(request)) [NSFileManager.defaultManager removeItemAtURL:request error:nil];
    if (winner) schedule();
    else notice("iCloud 연결됨 · 첫 저장 대기");
    return YES;
}

bool cloud_start(SDL_Window *w, const char *save_dir) {
    @autoreleasepool {
        window = w;
        if (!save_dir) return true;
        NSURL *root = [NSURL fileURLWithPath:@(save_dir) isDirectory:YES];
        NSURL *base = [root.URLByDeletingLastPathComponent URLByAppendingPathComponent:@"iCloudSync"];
        history = [[MHHistory alloc] initWithGame:[root URLByAppendingPathComponent:@"save_0"] base:base];
        queue = dispatch_queue_create("mhxx.icloud", DISPATCH_QUEUE_SERIAL);
        if (![history recover]) return false;
        if (!exists(local(@"enabled"))) return true;
        enabled = true;
        if (![NSFileManager.defaultManager createDirectoryAtURL:history.game withIntermediateDirectories:YES attributes:nil error:nil])
            return false;
        BOOL empty = !exists([history.game URLByAppendingPathComponent:@"system"]) &&
                     !exists([history.game URLByAppendingPathComponent:@"system_backup"]);
        if ((!empty && ![history record:device]) || !history.load || (empty && history.load.count)) {
            notice("동기화 보류 · 세이브 파일 확인 필요");
            return true;
        }
        NSURL *url = openFolder();
        if (url) drive = [[MHDrive alloc] initWithFolder:url];
        NSArray *remote = fetch();
        rt_log("[cloud] %s, %lu cloud versions\n", remote ? "connected" : "offline", (unsigned long)remote.count);
        if (!remote && !exists(local(@"restore"))) {
            if (history.load.count) schedule();
            notice("기기 세이브 사용 중 · 동기화 대기");
            return true;
        }
        return reconcile(history.load, remote);
    }
}

void cloud_panel(void) {
    @autoreleasepool {
        if (!history) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "iCloud 세이브",
                "기본 세이브 폴더를 사용하면 연결할 수 있어요.", window);
            return;
        }
        if (!drive) {
#ifdef MHXX_IPAD
            NSString *help = @"iCloud Drive에서 ‘MHXX Saves’ 폴더를 선택하세요. 처음이라면 같은 이름으로 새 폴더를 만드세요.";
#else
            NSString *help = @"iCloud Drive의 ‘MHXX Saves’ 폴더에 최근 세 번의 저장 기록을 보관합니다.";
#endif
            if (choose(@"iCloud 세이브", help, @[@"폴더 연결"]) < 0) return;
            if (![NSFileManager.defaultManager createDirectoryAtURL:history.base withIntermediateDirectories:YES attributes:nil error:nil]) {
                notice("세이브 폴더를 확인해 주세요");
                return;
            }
            NSURL *folder = openFolder();
            if (!folder || ![NSData.data writeToURL:local(@"enabled") atomically:YES]) {
                notice("연결되지 않음 · 기기 저장 유지");
                return;
            }
            @synchronized (history) { drive = [[MHDrive alloc] initWithFolder:folder]; }
            enabled = true;
            if (history.load.count) schedule();
            notice("연결됨 · 기존 기록은 재시작 후 적용");
            return;
        }
        NSArray<MHSave *> *versions = history.load;
        NSMutableArray *labels = [NSMutableArray array];
        for (MHSave *v in versions)
            [labels addObject:[(labels.count ? @"" : @"현재  ") stringByAppendingString:label(v)]];
        NSURL *request = local(@"restore");
        BOOL pending = exists(request);
        if (pending) [labels addObject:@"복원 예약 취소"];
        [labels addObject:@"동기화 끄기"];
        const char *message = status;
        NSString *text = pending ? @"다음 실행에 복원할 기록이 있어요." :
            message ? @(message) : @"첫 저장부터 최근 세 번의 기록을 보관해요.";
        int result = choose(@"iCloud 세이브", text, labels);
        if (result < 0) return;
        if ((NSUInteger)result == labels.count - 1) {
            if (choose(@"동기화를 끌까요?", @"저장한 파일은 두 기기와 iCloud에 남습니다.", @[@"이 기기에서 끄기"]) < 0) return;
            if (![NSFileManager.defaultManager removeItemAtURL:local(@"enabled") error:nil]) return;
            enabled = false;
            ++generation;
            @synchronized (history) { drive = nil; }
            [NSFileManager.defaultManager removeItemAtURL:request error:nil];
            notice("이 기기에서 동기화 꺼짐");
        } else if ((NSUInteger)result == versions.count) {
            if ([NSFileManager.defaultManager removeItemAtURL:request error:nil]) notice("복원 예약 취소됨");
        } else if (result == 0) {
            if (pending) [NSFileManager.defaultManager removeItemAtURL:request error:nil];
            notice("현재 세이브를 유지합니다");
        } else {
            MHSave *v = versions[result];
            if (choose(label(v), @"다음 실행 때 복원하고 iCloud에 새 기록으로 저장합니다. 현재 진행도도 따로 보관합니다.",
                       @[@"이 버전으로 복원"]) < 0) return;
            NSDictionary *intent = @{@"from":versions.firstObject.key, @"version":v.bytes};
            if ([intent writeToURL:request atomically:YES])
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "복원 예약 완료",
                    "앱을 완전히 종료하고 다시 열어 주세요. 다시 열기 전까지 예약을 취소할 수 있어요.", window);
            else notice("복원 예약 실패 · 기기 저장 유지");
        }
    }
}
