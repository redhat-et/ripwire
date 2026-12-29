// STATED FLOOR: two hops off a root (`h.rec.calls`) are a receiver the extractor records no shape for, so the name tier stands.
#pragma once
#include "record.h"

inline void twoHops( FxThread& h ) { h.rec.calls.store( 3 ); }
