// P0 smoke test for the repository foundation.
// This program verifies that the unprivileged C++17 toolchain, CTest, and
// sanitizer configuration can build and run a trivial binary.
// It does not implement plant physics, ECU firmware, HAL, or CAN logic.

#include <cstdint>

int main() {
    constexpr std::uint64_t kDefaultSimulationStepNs = 10'000'000;
    static_assert(kDefaultSimulationStepNs == 10'000'000ULL,
                  "Default simulation step must remain 10 ms in nanoseconds.");

    if (kDefaultSimulationStepNs == 0ULL) {
        return 1;
    }

    return 0;
}
