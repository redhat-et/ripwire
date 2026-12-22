// a caller-less host helper whose head spells `__global__` only inside a comment: not a GPU entry point (review 1080)
void /* __global__ */ cw_helper( float* x )
{
    x[0] = 3;
}
