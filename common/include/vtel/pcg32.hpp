#pragma once

#include <cstdint>

namespace vtel {

// PCG32 generator used by the deterministic plant model.
// Seeding follows the P1 contract: increment = (seed << 1) | 1, state starts at 0,
// then the generator advances once before the first noise draw.
class Pcg32 {
public:
    void seed(std::uint64_t seed_value) {
        state_ = 0;
        increment_ = (seed_value << 1u) | 1u;
        next_u32();
    }

    std::uint32_t next_u32() {
        const std::uint64_t old_state = state_;
        state_ = old_state * 6364136223846793005ULL + increment_;
        const auto xorshifted =
            static_cast<std::uint32_t>(((old_state >> 18u) ^ old_state) >> 27u);
        const auto rotation = static_cast<std::uint32_t>(old_state >> 59u);
        return (xorshifted >> rotation) |
               (xorshifted << ((0u - rotation) & 31u));
    }

    // Uniform sample in [0, 1).
    double next_unit() {
        return static_cast<double>(next_u32()) / 4294967296.0;
    }

private:
    std::uint64_t state_ = 0;
    std::uint64_t increment_ = 1;
};

}  // namespace vtel
