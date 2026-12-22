// a caller-less kernel whose `__global__` sits on the line above its name: still a GPU entry point (review 1080)
__global__
void ml_orphan( float* x )
{
    x[0] = 4;
}
