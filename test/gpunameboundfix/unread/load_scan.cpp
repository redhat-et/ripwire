#include <cuda.h>

void loadScan(CUmodule mod)
{
    CUfunction fn;
    cuModuleGetFunction(&fn, mod, "scanKernel");
}
