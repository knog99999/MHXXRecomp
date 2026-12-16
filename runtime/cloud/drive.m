#import "drive.h"

// Revisions are immutable. A late upload from another device creates a visible fork
// instead of racing a shared "latest" file. Never interpret a partial listing as empty.
@implementation MHDrive
- (instancetype)initWithFolder:(NSURL *)folder {
    if ((self = [super init])) _folder = folder;
    return self;
}

- (NSURL *)url:(MHSave *)version {
    return [_folder URLByAppendingPathComponent:[version.key stringByAppendingPathExtension:@"mhxxsave"]];
}

- (NSArray<MHSave *> *)read {
    NSFileManager *fm = NSFileManager.defaultManager;
    NSFileCoordinator *coordinator = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
    __block NSArray<NSURL *> *items;
    [coordinator coordinateReadingItemAtURL:_folder options:NSFileCoordinatorReadingWithoutChanges error:nil
                                byAccessor:^(NSURL *url) {
        items = [fm contentsOfDirectoryAtURL:url includingPropertiesForKeys:nil options:0 error:nil];
    }];
    if (!items) return nil;
    NSMutableArray *result = [NSMutableArray array];
    BOOL complete = YES;
    for (NSURL *url in items) {
        if ([url.lastPathComponent hasSuffix:@".mhxxsave.icloud"]) {
            NSString *name = [url.lastPathComponent.stringByDeletingPathExtension substringFromIndex:1];
            [fm startDownloadingUbiquitousItemAtURL:[_folder URLByAppendingPathComponent:name] error:nil];
            complete = NO;
            continue;
        }
        if (![url.pathExtension isEqual:@"mhxxsave"]) continue;
        NSString *status;
        [url getResourceValue:&status forKey:NSURLUbiquitousItemDownloadingStatusKey error:nil];
        if (status && ![status isEqual:NSURLUbiquitousItemDownloadingStatusCurrent]) {
            [fm startDownloadingUbiquitousItemAtURL:url error:nil];
            complete = NO;
            continue;
        }
        __block MHSave *save;
        [coordinator coordinateReadingItemAtURL:url options:0 error:nil byAccessor:^(NSURL *file) {
            NSDictionary *attrs = [fm attributesOfItemAtPath:file.path error:nil];
            if ([attrs.fileType isEqual:NSFileTypeRegular] && attrs.fileSize <= 10*1024*1024)
                save = [MHSave decode:[NSData dataWithContentsOfURL:file]];
        }];
        if (!save || ![url.lastPathComponent isEqual:[self url:save].lastPathComponent] || !save.pair) return nil;
        [result addObject:save];
    }
    return complete ? result : nil;
}

- (BOOL)publish:(NSArray<MHSave *> *)versions known:(NSArray<MHSave *> *)known {
    if (!known) return NO;
    NSArray *keys = [known valueForKey:@"key"];
    for (MHSave *v in versions.reverseObjectEnumerator) {
        if ([keys containsObject:v.key]) continue;
        NSFileCoordinator *coordinator = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
        __block BOOL written = NO;
        [coordinator coordinateWritingItemAtURL:[self url:v] options:0 error:nil byAccessor:^(NSURL *file) {
            if ([NSFileManager.defaultManager fileExistsAtPath:file.path])
                written = [v.bytes isEqual:[NSData dataWithContentsOfURL:file]];
            else
                written = [v.bytes writeToURL:file atomically:YES];
        }];
        if (!written) return NO;
    }
    return YES;
}

- (BOOL)uploaded:(MHSave *)version {
    NSNumber *value;
    [[self url:version] getResourceValue:&value forKey:NSURLUbiquitousItemIsUploadedKey error:nil];
    return value.boolValue;
}

- (void)prune:(NSArray<MHSave *> *)known keeping:(NSArray<MHSave *> *)versions {
    if (versions.count != 3 || MHTips([known arrayByAddingObjectsFromArray:versions]).count != 1) return;
    for (MHSave *v in versions) if (![self uploaded:v]) return;
    NSArray *keep = [versions valueForKey:@"key"];
    for (MHSave *v in known) {
        if ([keep containsObject:v.key] || ![versions.firstObject.parents containsObject:v.key]) continue;
        NSFileCoordinator *coordinator = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
        [coordinator coordinateWritingItemAtURL:[self url:v] options:NSFileCoordinatorWritingForDeleting error:nil
                                    byAccessor:^(NSURL *file) {
            if ([v.bytes isEqual:[NSData dataWithContentsOfURL:file]])
                [NSFileManager.defaultManager removeItemAtURL:file error:nil];
        }];
    }
}
@end
