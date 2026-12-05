int sw(int x) {
  int r = 0;
  switch (x) {
    case 1: r = 10; break;
    case 2: r = 20; break;
    case 3: r = 30; break;
    default: r = 0;
  }
  return r;
}

int bo(bool a, bool b, bool c) {
  if (a && b || c) { return 1; }
  return 0;
}

int te(bool a) {
  return a ? 1 : 2;
}

int nl(const int* xs, int nx, const int* ys, int ny) {
  int n = 0;
  for (int i = 0; i < nx; ++i) {
    for (int j = 0; j < ny; ++j) {
      if (xs[i] == ys[j]) { n += 1; }
    }
  }
  return n;
}

void t2(void (*f)(), void (*g)()) {
  try { f(); } catch (int) { g(); } catch (...) { g(); }
}

void tc(void (*f)(), void (*g)()) {
  try { f(); } catch (...) { g(); }
}
