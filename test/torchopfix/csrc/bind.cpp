// torchopfix: PyTorch custom-op registrations (test/torchopstopcheck.sh). Python reaches my_norm and my_add only through
// torch.ops._C.<op>, an edge the call graph does not hold.
#include <torch/library.h>

void my_norm( int x );
void my_add( int x );

TORCH_LIBRARY_EXPAND( TORCH_EXTENSION_NAME, ops )
{
    ops.def( "my_norm(Tensor x) -> ()" );
    ops.impl( "my_norm", torch::kCUDA, &my_norm );
}

STABLE_TORCH_LIBRARY_IMPL( _C, CUDA, m )
{
    m.impl( "my_add", TORCH_BOX( &my_add ) );
}
