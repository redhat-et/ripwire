#import <Metal/Metal.h>

@interface ObjCRenderer : NSObject
@end

@implementation ObjCRenderer
- (void)build:(id<MTLDevice>)device {
    id<MTLLibrary> library = [device newDefaultLibrary];
    id<MTLFunction> frag = [library newFunctionWithName:@"sceneFragment"];
    (void)frag;
}
@end
