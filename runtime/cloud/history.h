// A revision always holds both files. No paths or filenames come from the cloud.
#import <Foundation/Foundation.h>

enum { MHFileSize = 4726188 };

@interface MHSave : NSObject
@property(readonly) NSData *bytes;
@property(readonly) NSString *key, *device, *digest;
@property(readonly) NSDate *date;
@property(readonly) NSArray<NSString *> *parents;
@property(readonly) NSData *pair;
+ (instancetype)decode:(NSData *)bytes;
+ (instancetype)snapshot:(NSData *)pair device:(NSString *)device date:(NSDate *)date parents:(NSArray<MHSave *> *)tips;
@end

NSArray<MHSave *> *MHTips(NSArray<MHSave *> *versions);
NSArray<MHSave *> *MHTimeline(MHSave *head, NSArray<MHSave *> *versions);

@interface MHHistory : NSObject
@property(readonly) NSURL *game, *base;
@property(readonly) NSData *pair;
- (instancetype)initWithGame:(NSURL *)game base:(NSURL *)base;
- (NSArray<MHSave *> *)load;
- (BOOL)record:(NSString *)device;
- (BOOL)recover;
- (BOOL)install:(NSArray<MHSave *> *)versions;
@end
