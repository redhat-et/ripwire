namespace one { struct Other { int w; }; using HedgeRef = Other; }
using HedgeRef = HedgeBlob;
void loadHedge(CUmodule m) { CUfunction fn; cuModuleGetFunction(&fn, m, "HedgeBlob"); }
