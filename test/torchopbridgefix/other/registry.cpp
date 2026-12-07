// No torch-library signal in this file: a plain registry with an impl() method.
#include <string>

struct Registry {
  void impl(const char* name, void (*fn)()) {}
};

void foo() {}

void register_all(Registry& x) {
  x.impl("foo", &foo);
}
