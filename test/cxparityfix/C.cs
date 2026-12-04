class C {
  int Sw(int x) {
    int r = 0;
    switch (x) {
      case 1: r = 10; break;
      case 2: r = 20; break;
      case 3: r = 30; break;
      default: r = 0; break;
    }
    return r;
  }

  int Swx(int x) {
    return x switch { 1 => 10, 2 => 20, 3 => 30, _ => 0 };
  }

  int Bo(bool a, bool b, bool c) {
    if (a && b || c) { return 1; }
    return 0;
  }

  int Te(bool a) {
    return a ? 1 : 2;
  }

  int Nl(int[] xs, int[] ys) {
    int n = 0;
    foreach (var i in xs) {
      foreach (var j in ys) {
        if (i == j) { n += 1; }
      }
    }
    return n;
  }

  void T2(System.Action f, System.Action g) {
    try { f(); } catch (System.ArgumentException) { g(); } catch (System.Exception) { g(); }
  }

  void Tc(System.Action f, System.Action g) {
    try { f(); } catch (System.Exception) { g(); }
  }

  int? Nc(int? a, int b) {
    return a ?? b;
  }
}
