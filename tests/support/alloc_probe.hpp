// Interface to the global allocation counter in alloc_counter.cpp.
#pragma once

namespace genesis_test {

void start_counting();
void stop_counting();
long long allocation_count();

// RAII helper: counts allocations for the duration of a scope.
class AllocationProbe {
public:
    AllocationProbe() { start_counting(); }
    ~AllocationProbe() { stop_counting(); }
    AllocationProbe(const AllocationProbe&) = delete;
    AllocationProbe& operator=(const AllocationProbe&) = delete;

    long long count() const { return allocation_count(); }
};

}  // namespace genesis_test
