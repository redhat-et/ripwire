export function sw(x: number): number {
  let r = 0;
  switch (x) {
    case 1: r = 10; break;
    case 2: r = 20; break;
    case 3: r = 30; break;
    default: r = 0;
  }
  return r;
}

export function bo(a: boolean, b: boolean, c: boolean): number {
  if (a && b || c) { return 1; }
  return 0;
}

export function te(a: boolean): number {
  return a ? 1 : 2;
}

export function nl(xs: number[], ys: number[]): number {
  let n = 0;
  for (const i of xs) {
    for (const j of ys) {
      if (i === j) { n += 1; }
    }
  }
  return n;
}

export function tc(f: () => void, g: () => void): void {
  try { f(); } catch (e) { g(); } finally { g(); }
}

export function nc(a: number | null, b: number): number {
  return a ?? b;
}

export function oc(a: { b?: { c?: number } } | null): number | undefined {
  return a?.b?.c;
}
export function la(xs: number[]): number[] {
  return xs.map((x) => x + 1);
}
