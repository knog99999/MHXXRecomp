// Exercise the actual commit queue and pre-boot merge with two local "devices".
// Inject a private provider. Never touch an iCloud container or the user's saves.
#import "cloud/cloud.m"
#include <assert.h>

@interface LocalDrive : MHDrive
@end
@implementation LocalDrive
- (BOOL)uploaded:(MHSave *)v { return v != nil; }
@end

void rt_log(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);
}

static MHHistory *makeHistory(NSURL *dir, NSString *name) {
    NSURL *base = [dir URLByAppendingPathComponent:name];
    NSURL *save = [base URLByAppendingPathComponent:@"save/save_0"];
    assert([NSFileManager.defaultManager createDirectoryAtURL:save withIntermediateDirectories:YES attributes:nil error:nil]);
    return [[MHHistory alloc] initWithGame:save base:base];
}
static void drain(void) {
    dispatch_sync(queue, ^{});
    assert(!strcmp(cloud_notice(), "iCloud 저장 완료"));
}
static void writePair(int byte) {
    NSMutableData *file = [NSMutableData dataWithLength:MHFileSize];
    for (NSString *name in @[@"system", @"system_backup"]) {
        memset(file.mutableBytes, byte++, file.length);
        assert([file writeToURL:[history.game URLByAppendingPathComponent:name] atomically:YES]);
    }
    cloud_commit();
    drain();
}

int main(void) {
    @autoreleasepool {
        NSURL *dir = [NSURL fileURLWithPath:[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString]];
        MHHistory *a = makeHistory(dir, @"A"), *b = makeHistory(dir, @"B");
        drive = [[LocalDrive alloc] initWithFolder:dir];
        queue = dispatch_queue_create("test.cloud", DISPATCH_QUEUE_SERIAL);
        enabled = true;
        history = a;
        writePair(1);
        NSData *first = a.pair;
        history = b;
        assert(reconcile(b.load, fetch()));
        drain();
        assert([b.pair isEqual:first]);
        writePair(2);
        assert([a.pair isEqual:first] && ![a.pair isEqual:b.pair]); // never replace a running game
        history = a;
        assert(reconcile(a.load, fetch()));
        drain();
        assert([a.pair isEqual:b.pair]);
        writePair(3);
        NSArray<MHSave *> *versions = a.load;
        assert(versions.count == 3 && drive.read.count == 3);
        NSDictionary *restore = @{@"from":versions.firstObject.key, @"version":versions.lastObject.bytes};
        assert([restore writeToURL:local(@"restore") atomically:YES]);
        assert(![a.pair isEqual:first]);
        assert(reconcile(a.load, fetch()));
        drain();
        assert([a.pair isEqual:first] && !exists(local(@"restore")));
        assert(drive.read.count == 3 && [a.load[1].pair isEqual:versions.firstObject.pair]);
        history = b;
        assert(reconcile(b.load, fetch()));
        drain();
        assert([b.pair isEqual:first]);
        assert([NSFileManager.defaultManager removeItemAtURL:dir error:nil]);
        puts("Two-device commit, startup sync and scheduled restore: OK");
    }
}
