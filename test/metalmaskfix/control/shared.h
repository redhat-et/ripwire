// CONTROL (review e1 G2): an OpenCL-flavoured C++ header. Two `constant <scalar>` lines and a C++ type named `thread` are
// no Metal evidence: no Metal include, `using namespace metal` or attribute. Its first parse holds an error, so a mask
// WOULD be tried here; it must not be, and `thread worker(…)` must stay a use of the type `thread`.
#pragma once
struct thread { explicit thread(int h); int h; };
int mm_shared_handle();
int mm_shared_use(const thread& t);

constant int kA = 1;
constant float kB = 2.0f;

inline int mm_shared_run() {
    thread worker(mm_shared_handle());
    return mm_shared_use(worker);
}
