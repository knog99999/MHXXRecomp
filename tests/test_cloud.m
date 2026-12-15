#import "cloud/drive.h"
#include <assert.h>

@interface TestDrive : MHDrive
@property BOOL confirmed;
@end
@implementation TestDrive
- (BOOL)uploaded:(MHSave *)version { return self.confirmed && version != nil; }
@end

static NSData *pair(int byte) {
    NSMutableData *data = [NSMutableData dataWithLength:2 * MHFileSize];
    memset(data.mutableBytes, byte, data.length);
    return data;
}

int main(void) {
    @autoreleasepool {
        NSURL *dir = [NSURL fileURLWithPath:[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString]];
        NSFileManager *fm = NSFileManager.defaultManager;
        NSURL *game = [dir URLByAppendingPathComponent:@"save/save_0"];
        NSURL *base = [dir URLByAppendingPathComponent:@"iCloudSync"];
        for (NSURL *p in @[game, base]) assert([fm createDirectoryAtURL:p withIntermediateDirectories:YES attributes:nil error:nil]);
        MHHistory *h = [[MHHistory alloc] initWithGame:game base:base];
        MHSave *mac = [MHSave snapshot:pair(1) device:@"Mac" date:NSDate.date parents:@[]];
        MHSave *pad = [MHSave snapshot:pair(2) device:@"iPad" date:NSDate.distantPast parents:@[mac]];
        assert(![MHSave snapshot:NSData.data device:@"Mac" date:NSDate.date parents:@[]]);
        assert([[MHSave decode:mac.bytes].pair isEqual:pair(1)]);
        assert(![MHSave decode:[mac.bytes subdataWithRange:NSMakeRange(0, 43)]]);
        assert([MHTips(@[mac,pad,mac]) isEqual:@[pad]]); // device clock went backwards
        assert([h install:@[mac]]);
        assert(([h install:@[pad,mac]]));
        assert([h.pair isEqual:pair(2)]);
        assert([h.load.firstObject.key isEqual:pad.key]);
        assert([h record:@"iPad"] && h.load.count == 2); // duplicate commit
        NSMutableArray *all = [@[mac,pad] mutableCopy];
        for (int i = 3; i <= 6; i++) {
            MHSave *v = [MHSave snapshot:pair(i) device:@"Mac" date:NSDate.date parents:@[all.lastObject]];
            [all addObject:v];
            assert([h install:MHTimeline(v,all)]);
        }
        NSArray<MHSave *> *latest = h.load;
        assert(latest.count == 3 && [latest.lastObject.pair isEqual:pair(4)]);
        assert(MHTips([latest arrayByAddingObject:mac]).count == 1);
        TestDrive *drive = [[TestDrive alloc] initWithFolder:dir];
        assert(drive.read && !drive.read.count);
        assert([drive publish:all known:drive.read]);
        [drive prune:drive.read keeping:latest];
        assert(drive.read.count == 6);
        drive.confirmed = YES;
        [drive prune:drive.read keeping:latest];
        assert(drive.read.count == 3);
        assert([drive publish:latest known:drive.read] && drive.read.count == 3);
        NSURL *broken = [dir URLByAppendingPathComponent:@"incomplete.mhxxsave"];
        assert([NSData.data writeToURL:broken atomically:YES] && !drive.read);
        assert(![drive publish:latest known:drive.read]);
        assert([fm removeItemAtURL:broken error:nil]);
        MHSave *branch = [MHSave snapshot:pair(7) device:@"iPad" date:NSDate.date parents:@[pad]];
        NSArray *tips = MHTips([latest arrayByAddingObject:branch]);
        assert(tips.count == 2);
        assert([drive publish:@[branch] known:drive.read]);
        [drive prune:drive.read keeping:latest];
        assert(drive.read.count == 4 && MHTips(drive.read).count == 2);
        MHSave *restore = [MHSave snapshot:latest.lastObject.pair device:@"Mac" date:NSDate.date parents:tips];
        assert(MHTips([tips arrayByAddingObject:restore]).count == 1);
        assert([h install:MHTimeline(restore, [latest arrayByAddingObject:branch])]);
        assert([h.pair isEqual:pair(4)] && h.load.count == 3);
        assert([fm fileExistsAtPath:[base URLByAppendingPathComponent:@"undo"].path]);
        // Interrupted replacement, even if one file is missing, completes before boot.
        assert([fm copyItemAtURL:[base URLByAppendingPathComponent:@"state"] toURL:[base URLByAppendingPathComponent:@"pending"] error:nil]);
        assert([fm removeItemAtURL:[game URLByAppendingPathComponent:@"system"] error:nil]);
        assert(!h.pair && [h recover] && [h.pair isEqual:pair(4)]);
        assert([NSData.data writeToURL:[game URLByAppendingPathComponent:@"system.mhgu-commit"] atomically:YES]);
        assert(!h.pair && ![h install:@[mac]] && ![h record:@"Mac"]);
        assert([h.load.firstObject.key isEqual:restore.key]);
        assert([fm removeItemAtURL:dir error:nil]);
        puts("History, offline forks, rollback, recovery and retention: OK");
    }
}
