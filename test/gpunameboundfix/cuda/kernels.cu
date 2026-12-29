__global__ void addKernel(float *out, const float *a, const float *b)
{
    out[threadIdx.x] = a[threadIdx.x] + b[threadIdx.x];
}

__global__ void orphanKernel(float *out)
{
    report_arch("orphanKernel");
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
