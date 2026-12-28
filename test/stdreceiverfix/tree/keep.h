// NEGATIVES: a receiver of the in-tree type keeps its proven edge; an unproven receiver keeps the name tier as before.
#pragma once
#include "model.h"
#include <atomic>

struct FxOwner
{
    FxNotedModel  model;
    FxNotedModel  models[ 2 ];
    FxNotedModel* modelPtr = nullptr;
    // (K1) the in-tree type, by field, through `->`, by local and by parameter
    void keepField() { model.store( 1 ); }
    void keepArrow() { modelPtr->store( 2 ); }
    // (K3) an element of an in-tree array: no std proof, so whatever the name tier answered stands
    void keepElement() { models[ 0 ].store( 5 ); }
};
inline void keepLocal()
{
    FxNotedModel m;
    m.store( 3 );
}
inline void keepParam( FxNotedModel& m ) { m.store( 4 ); }
// (K2) an untyped receiver (a template parameter) keeps the name tier, hedged — P3 RECEIVER-FANOUT's case, unchanged here
template<class T> void untyped( T& t ) { t.store( 6 ); }
