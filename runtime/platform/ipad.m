// The app's Documents directory is exposed via Finder and Files. Keep the app
// bundle read-only and store no absolute container paths across installations.
#import <Foundation/Foundation.h>
#import <AVFoundation/AVCaptureDevice.h>
#import <AVFoundation/AVMediaFormat.h>
#include <SDL3/SDL.h>
#include <unistd.h>
#include "../platform.h"

extern void rt_log(const char *fmt, ...);

IpadMicAccess ipad_mic_access(void) {
    // The game thread checks again only while capture is still wanted. The
    // permission callback must never reopen a cancelled test or a departed hub.
    static SDL_AtomicInt pending;
    if (SDL_GetAtomicInt(&pending)) return IPAD_MIC_WAIT;
    @autoreleasepool {
        AVAuthorizationStatus status = [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio];
        if (status == AVAuthorizationStatusAuthorized) return IPAD_MIC_ALLOWED;
        if (status != AVAuthorizationStatusNotDetermined) return IPAD_MIC_DENIED;
        if (SDL_CompareAndSwapAtomicInt(&pending, 0, 1)) {
            [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL granted) {
                (void)granted;
                SDL_SetAtomicInt(&pending, 0);
            }];
        }
        return IPAD_MIC_WAIT;
    }
}

static const char *heat_label(NSProcessInfoThermalState state) {
    switch (state) {
        case NSProcessInfoThermalStateNominal: return "정상";
        case NSProcessInfoThermalStateFair: return "약간 높음";
        case NSProcessInfoThermalStateSerious: return "높음";
        case NSProcessInfoThermalStateCritical: return "매우 높음";
        default: return "확인 불가";
    }
}

const char *ipad_thermal_label(void) {
    return heat_label(NSProcessInfo.processInfo.thermalState);
}

void ipad_power_init(void) {
    // Limit startup bursts on a passively cooled device. Keep the renderer's
    // existing priority for visible draws and respect explicit test overrides.
    setenv("MHGU_PIPE_WORKERS", "3", 0);
    setenv("MHGU_WARM_WORKERS", "1", 0);
    // Read once before subscribing. The system supplies a level, not degrees.
    rt_log("[iPad] thermal state: %s\n", ipad_thermal_label());
    [NSNotificationCenter.defaultCenter addObserverForName:NSProcessInfoThermalStateDidChangeNotification
            object:nil queue:nil usingBlock:^(NSNotification *note) {
        (void)note;
        rt_log("[iPad] thermal state: %s\n", ipad_thermal_label());
    }];
}

bool plat_user_dir(char *buf, size_t size) {
    NSURL *dir = [NSFileManager.defaultManager URLsForDirectory:NSDocumentDirectory
                                                     inDomains:NSUserDomainMask].firstObject;
    return dir && [dir getFileSystemRepresentation:buf maxLength:size];
}

bool ipad_setup_documents(void) {
    @autoreleasepool {
        char path[PATH_MAX];
        if (!plat_user_dir(path, sizeof path) || chdir(path) != 0) {
            plat_error_box("앱의 문서 폴더를 열 수 없습니다.");
            return false;
        }
        NSFileManager *fs = NSFileManager.defaultManager;
        for (NSString *name in @[@"data", @"save", @"mods", @"textures/load"]) {
            NSError *error = nil;
            if (![fs createDirectoryAtPath:name withIntermediateDirectories:YES attributes:nil error:&error]) {
                plat_error_box(error.localizedDescription.UTF8String);
                return false;
            }
        }
        return true;
    }
}

bool ipad_retry_files(const char *message) {
    // A first launch without data must leave a visible, usable app, including
    // after importing files from Finder while it is still running.
    char text[1500];
    snprintf(text, sizeof text, "파일 앱에서 ‘나의 iPad → 몬스터헌터 더블크로스 → data’에 일본판 1.5.1의 "
             "exefs와 romfs 폴더를 넣어 주세요. 복사가 끝나면 다시 확인을 누르세요.\n\n%s", message);
    const SDL_MessageBoxButtonData button = {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "다시 확인"};
    const SDL_MessageBoxData box = {
        .flags = SDL_MESSAGEBOX_INFORMATION, .title = "게임 파일 확인", .message = text,
        .numbuttons = 1, .buttons = &button
    };
    int result = 0;
    return SDL_ShowMessageBox(&box, &result) && result == 1;
}
