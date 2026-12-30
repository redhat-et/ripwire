#define DISPATCH_TYPES(T, NAME, ...) __VA_ARGS__()

void dispatchIt(int t)
{
    DISPATCH_TYPES(t, "labelKernel", [&] { return; });
}
