class J {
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

  int swx(int x) {
    return switch (x) {
      case 1 -> 10;
      case 2 -> 20;
      case 3 -> 30;
      default -> 0;
    };
  }

  int bo(boolean a, boolean b, boolean c) {
    if (a && b || c) { return 1; }
    return 0;
  }

  int te(boolean a) {
    return a ? 1 : 2;
  }

  int nl(int[] xs, int[] ys) {
    int n = 0;
    for (int i : xs) {
      for (int j : ys) {
        if (i == j) { n += 1; }
      }
    }
    return n;
  }

  void t2(Runnable f, Runnable g) {
    try { f.run(); } catch (IllegalStateException e) { g.run(); } catch (RuntimeException e) { g.run(); }
  }

  void tc(Runnable f, Runnable g) {
    try { f.run(); } catch (RuntimeException e) { g.run(); }
  }

  int swn(Object x) {
    return switch (x) {
      case Integer i -> 10;
      case String t -> 20;
      case Long l -> 30;
      case null, default -> 0;
    };
  }
}
