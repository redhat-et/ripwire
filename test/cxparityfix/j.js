function sw(x) {
  let r = 0;
  switch (x) {
    case 1: r = 10; break;
    case 2: r = 20; break;
    case 3: r = 30; break;
    default: r = 0;
  }
  return r;
}

function bo(a, b, c) {
  if (a && b || c) { return 1; }
  return 0;
}

function te(a) {
  return a ? 1 : 2;
}

function nl(xs, ys) {
  let n = 0;
  for (const i of xs) {
    for (const j of ys) {
      if (i === j) { n += 1; }
    }
  }
  return n;
}

function tc(f, g) {
  try { f(); } catch (e) { g(); } finally { g(); }
}

function nc(a, b) {
  return a ?? b;
}

function oc(a: { b?: { c? } } | null) {
  return a?.b?.c;
}
