#import <Metal/Metal.h>

@interface ObjCShade : NSObject
@end

@implementation ObjCShade
- (id<MTLFunction>)shade:(id<MTLLibrary>)library values:(MTLFunctionConstantValues *)values {
    NSError *err = nil;
    return [library newFunctionWithName:@"shadeKernel" constantValues:values error:&err];
}
@end
