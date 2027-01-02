#include <hip/hip_runtime.h>

void loadOrphan(hipModule_t mod)
{
    hipFunction_t f;
    hipModuleGetFunction(&f, mod, "orphanKernel");
}
