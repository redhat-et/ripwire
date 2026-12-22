// CONTROL: a C++ host header that uses the same words as ordinary identifiers and types, and holds an error the
// mask cannot reduce. Nothing here is a Metal qualifier: this file must come out exactly as it did before.
#pragma once

namespace mm_host {

struct device {
    int id;
};

struct thread {
    int handle;
};

int mm_host_open(const device& target);

inline int mm_host_start(device& device, thread& worker) {
    thread spare;
    spare.handle = worker.handle;
    int kernel = mm_host_open(device);
    int vertex = kernel + spare.handle;
    return vertex;
}

inline int mm_host_broken(int value) {
    int fragment = value @ 2;
    return fragment;
}

}   // namespace mm_host
