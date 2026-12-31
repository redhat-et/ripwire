#include <cuda.h>

void loadUnread(CUmodule mod)
{
    CUfunction fn;
    cuModuleGetFunction(&fn, mod, "unreadKernel");
}
