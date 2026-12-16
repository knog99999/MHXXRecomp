#import "history.h"
#import <CommonCrypto/CommonDigest.h>
#include <zlib.h>

static NSString *digest(NSData *data) {
    uint8_t bytes[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(data.bytes, (CC_LONG)data.length, bytes);
    char hex[2 * CC_SHA256_DIGEST_LENGTH + 1];
    for (size_t i = 0; i < sizeof bytes; ++i) snprintf(hex + i * 2, 3, "%02x", bytes[i]);
    return @(hex);
}

static NSData *encode(id value) {
    return [NSPropertyListSerialization dataWithPropertyList:value format:NSPropertyListBinaryFormat_v1_0 options:0 error:nil];
}

static id decode(NSData *data) {
    return data ? [NSPropertyListSerialization propertyListWithData:data options:0 format:nil error:nil] : nil;
}

@implementation MHSave {
    NSData *_compressed;
}

+ (instancetype)snapshot:(NSData *)pair device:(NSString *)device date:(NSDate *)date parents:(NSArray<MHSave *> *)tips {
    if (pair.length != MHFileSize * 2) return nil;
    // Immediate parents first so resolving a fork keeps both choices in the three slots.
    NSMutableOrderedSet *ids = [NSMutableOrderedSet orderedSet];
    for (MHSave *tip in tips) [ids addObject:tip.key];
    for (MHSave *tip in tips) [ids addObjectsFromArray:tip.parents];
    // Older unrecognised ancestors will ask for conflict resolution, never silently win by clock.
    NSArray *parents = [ids.array subarrayWithRange:NSMakeRange(0, MIN(ids.count, 512))];
    uLongf n = compressBound(pair.length);
    NSMutableData *buf = [NSMutableData dataWithLength:n];
    if (compress2(buf.mutableBytes, &n, pair.bytes, pair.length, Z_BEST_SPEED) != Z_OK) return nil;
    buf.length = n;
    return [self decode:encode(@{@"format":@1, @"device":device, @"date":date, @"parents":parents,
                                 @"sha256":digest(pair), @"data":buf})];
}

+ (instancetype)decode:(NSData *)bytes {
    if (![bytes isKindOfClass:NSData.class] || bytes.length > 10*1024*1024) return nil;
    NSDictionary *d = decode(bytes);
    if (![d isKindOfClass:NSDictionary.class] || ![d[@"format"] isEqual:@1] ||
        ![d[@"date"] isKindOfClass:NSDate.class] || ![@[@"Mac", @"iPad"] containsObject:d[@"device"]] ||
        ![d[@"parents"] isKindOfClass:NSArray.class] || [d[@"parents"] count] > 512 ||
        ![d[@"data"] isKindOfClass:NSData.class] || ![d[@"sha256"] isKindOfClass:NSString.class]) return nil;
    for (NSString *key in d[@"parents"])
        if (![key isKindOfClass:NSString.class] || key.length != 64) return nil;
    MHSave *save = [MHSave new];
    save->_bytes = bytes;
    save->_key = digest(bytes);
    save->_date = d[@"date"];
    save->_device = d[@"device"];
    save->_parents = d[@"parents"];
    save->_digest = d[@"sha256"];
    save->_compressed = d[@"data"];
    return save;
}

- (NSData *)pair {
    uLongf n = MHFileSize * 2;
    NSMutableData *out = [NSMutableData dataWithLength:n];
    if (uncompress(out.mutableBytes, &n, _compressed.bytes, _compressed.length) != Z_OK ||
        n != out.length || ![digest(out) isEqual:_digest]) return nil;
    return out;
}
@end

NSArray<MHSave *> *MHTips(NSArray<MHSave *> *versions) {
    NSMutableSet *seen = [NSMutableSet set];
    for (MHSave *v in versions) [seen addObjectsFromArray:v.parents];
    NSMutableArray *tips = [NSMutableArray array];
    for (MHSave *v in versions) {
        if ([seen containsObject:v.key]) continue;
        [tips addObject:v];
        [seen addObject:v.key];
    }
    return tips;
}

NSArray<MHSave *> *MHTimeline(MHSave *head, NSArray<MHSave *> *versions) {
    NSMutableArray *result = [NSMutableArray arrayWithObject:head];
    for (NSString *key in head.parents) {
        for (MHSave *v in versions) {
            if ([v.key isEqual:key]) { [result addObject:v]; break; }
        }
        if (result.count == 3) break;
    }
    return result;
}

static NSArray<MHSave *> *unpack(NSData *state) {
    NSArray *data = decode(state);
    if (![data isKindOfClass:NSArray.class] || !data.count || data.count > 3) return nil;
    NSMutableArray *versions = [NSMutableArray array];
    for (NSData *bytes in data) {
        MHSave *v = [MHSave decode:bytes];
        if (!v || (versions.count && ![[versions.firstObject parents] containsObject:v.key])) return nil;
        [versions addObject:v];
    }
    return versions;
}

@implementation MHHistory
- (instancetype)initWithGame:(NSURL *)game base:(NSURL *)base {
    if ((self = [super init])) { _game = game; _base = base; }
    return self;
}

- (NSData *)pair {
    NSMutableData *pair = [NSMutableData dataWithCapacity:MHFileSize * 2];
    for (NSString *name in @[@"system", @"system_backup"]) {
        NSURL *url = [_game URLByAppendingPathComponent:name];
        NSDictionary *attrs = [NSFileManager.defaultManager attributesOfItemAtPath:url.path error:nil];
        if (![attrs.fileType isEqual:NSFileTypeRegular] || attrs.fileSize != MHFileSize ||
            [NSFileManager.defaultManager fileExistsAtPath:[url.path stringByAppendingString:@".mhgu-commit"]]) return nil;
        NSData *data = [NSData dataWithContentsOfURL:url];
        if (data.length != MHFileSize) return nil;
        [pair appendData:data];
    }
    return pair;
}

- (NSURL *)file:(NSString *)name { return [_base URLByAppendingPathComponent:name]; }

- (NSArray<MHSave *> *)load {
    NSURL *url = [self file:@"state"];
    if (![NSFileManager.defaultManager fileExistsAtPath:url.path]) return @[];
    return unpack([NSData dataWithContentsOfURL:url]);
}

- (BOOL)record:(NSString *)device {
    NSArray<MHSave *> *local = self.load;
    NSData *pair = self.pair;
    if (!local || !pair) return NO;
    if ([local.firstObject.digest isEqual:digest(pair)]) return YES;
    MHSave *v = [MHSave snapshot:pair device:device date:NSDate.date parents:local.count ? @[local.firstObject] : @[]];
    if (!v) return NO;
    return [encode([MHTimeline(v, local) valueForKey:@"bytes"]) writeToURL:[self file:@"state"] atomically:YES];
}

// A crash between the two renames must not expose half of a save to the game.
- (BOOL)recover {
    NSURL *pending = [self file:@"pending"];
    if (![NSFileManager.defaultManager fileExistsAtPath:pending.path]) return YES;
    NSData *state = [NSData dataWithContentsOfURL:pending];
    NSData *pair = unpack(state).firstObject.pair;
    if (!pair) return NO;
    NSUInteger offset = 0;
    for (NSString *name in @[@"system", @"system_backup"]) {
        NSURL *url = [_game URLByAppendingPathComponent:name];
        NSData *data = [pair subdataWithRange:NSMakeRange(offset, MHFileSize)];
        if (![data writeToURL:url atomically:YES]) return NO;
        offset += MHFileSize;
    }
    return [pair isEqual:self.pair] && [state writeToURL:[self file:@"state"] atomically:YES] &&
           [NSFileManager.defaultManager removeItemAtURL:pending error:nil];
}

- (BOOL)install:(NSArray<MHSave *> *)versions {
    NSData *state = encode([versions valueForKey:@"bytes"]);
    if (!unpack(state).firstObject.pair) return NO;
    NSArray<MHSave *> *local = self.load;
    if (!local) return NO;
    if (local.count) {
        NSData *pair = self.pair;
        if (!pair || ![local.firstObject.digest isEqual:digest(pair)]) return NO;
        if ([versions.firstObject.digest isEqual:local.firstObject.digest])
            return [state writeToURL:[self file:@"state"] atomically:YES];
        if (![encode([local valueForKey:@"bytes"]) writeToURL:[self file:@"undo"] atomically:YES]) return NO;
    } else if ([NSFileManager.defaultManager fileExistsAtPath:[_game URLByAppendingPathComponent:@"system"].path] ||
               [NSFileManager.defaultManager fileExistsAtPath:[_game URLByAppendingPathComponent:@"system_backup"].path]) {
        return NO;
    }
    return [state writeToURL:[self file:@"pending"] atomically:YES] && [self recover];
}
@end
