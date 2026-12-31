__global__ void tmplKernel(float *out)
{
    out[threadIdx.x] = 2.0f;
}

__global__ void nestKernel(float *out)
{
    out[threadIdx.x] = 3.0f;
}

__global__ void turboKernel(float *out)
{
    out[threadIdx.x] = 4.0f;
}

__global__ void macroTmplKernel(float *out)
{
    out[threadIdx.x] = 5.0f;
}

__global__ void pyCmpKernel(float *out)
{
    out[threadIdx.x] = 6.0f;
}
