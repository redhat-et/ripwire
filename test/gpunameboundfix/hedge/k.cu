struct HedgeBlob { int v; };
__global__ void HedgeBlob(float *x) { x[blockIdx.z] = 4.0f; }
