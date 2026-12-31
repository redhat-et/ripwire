#include <module.h>

void bindTemplated(Module &mod)
{
    auto f = mod.get_function<void(float *)>("tmplKernel");
    auto g = load<std::vector<int>>("nestKernel");
    CHECK_NAME<int>("macroTmplKernel");
    f(nullptr);
    g(nullptr);
}
