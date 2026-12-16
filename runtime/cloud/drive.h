#import "history.h"

// Call only from the file queue. No provider operation may hold the game filesystem lock.
@interface MHDrive : NSObject
@property(readonly) NSURL *folder;
- (instancetype)initWithFolder:(NSURL *)folder;
- (NSArray<MHSave *> *)read;
- (BOOL)publish:(NSArray<MHSave *> *)versions known:(NSArray<MHSave *> *)known;
- (BOOL)uploaded:(MHSave *)version;
- (void)prune:(NSArray<MHSave *> *)known keeping:(NSArray<MHSave *> *)versions;
@end
