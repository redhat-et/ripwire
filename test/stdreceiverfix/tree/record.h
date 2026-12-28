// The receivers WRITTEN as a standard type (std::atomic of a builtin or of a pointer, an array of them, std::optional, std::mutex):
// each `.store` / `.load` / `.exchange` / `.lock` / `.value` below is the standard library's own member, never FxNotedModel's.
#pragma once
#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>

struct FxSite;

struct FxRecord
{
    std::atomic<uint64_t>    calls { 0 };
    std::atomic<uint64_t>    events[ 4 ] {};
    std::atomic<const FxSite*> parent { nullptr };
    std::optional<int>       cached;
    std::mutex               mtx;
#if FX_PMC
    std::atomic<uint64_t>    counters[ 2 ] {};
#endif

    // (P1) a field of the caller's own class, by bare name and through `this->`
    void fieldBare() { calls.store( calls.load() + 1 ); }
    void fieldThis() { this->calls.exchange( 7 ); }
    // (P2) an element of a field array of std::atomic
    void fieldElement( unsigned i ) { events[ i ].store( events[ i ].load() + 1 ); }
    void fieldElementThis( unsigned i ) { this->events[ i ].store( 2 ); }
    // (P3) a std::atomic of a pointer type, std::optional of a builtin, std::mutex
    void fieldPointerAtomic() { parent.store( nullptr ); }
    int  fieldOptional() { return cached.value(); }
    void fieldMutex() { mtx.lock(); }
    // (P6) a member declared inside a conditional block (src/infra/profileScope.h's `#if PROFILE_PMC` events array)
    void fieldUnderIf() { counters[ 1 ].store( 4 ); }
};

struct FxThread
{
    std::atomic<bool> retired { false };
    FxRecord            rec;
};

// (P4) one hop off a typed root: a pointer, a reference, a value
inline void viaPointer( FxThread* d ) { d->retired.store( true ); }
inline void viaPointerField( FxRecord* r ) { r->parent.store( nullptr ); }
inline void viaReference( FxThread& t ) { t.retired.store( false ); }
inline void viaElementOfRoot( FxRecord* r ) { r->events[ 1 ].store( 3 ); }
// (P5) a local written std::atomic
inline int localAtomic()
{
    std::atomic<int> x { 0 };
    x.store( 1 );
    return x.load();
}
