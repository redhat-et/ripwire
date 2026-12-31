__global__ void unreadKernel(float *out)
{
    out[threadIdx.x] = 7.0f;
}
