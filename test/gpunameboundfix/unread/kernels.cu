__global__ void scanKernel(float *out)
{
    out[threadIdx.x] = 8.0f;
}
