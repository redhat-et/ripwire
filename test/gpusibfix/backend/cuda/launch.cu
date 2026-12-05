// DECOY: a HOST function (no __global__) in the CUDA backend whose normalized name is also "softmax".
// It is not a kernel, so it is nobody's backend sibling.
void softmax( float* y, int n )
{
    for( int i = 0; i < n; ++i )
    {
        y[i] = 0.0f;
    }
}
