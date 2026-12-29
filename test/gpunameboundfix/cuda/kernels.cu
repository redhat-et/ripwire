__global__ void addKernel(float *out, const float *a, const float *b, int n)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i < n) { out[i] = a[i] + b[i]; }
}

__global__ void orphanKernel(float *out)
{
    out[threadIdx.x] = 0.0f;
}

__global__ void launchedKernel(float *out)
{
    out[threadIdx.x] = 1.0f;
}

void hostLaunch(float *out)
{
    launchedKernel<<<1, 32>>>(out);
}
