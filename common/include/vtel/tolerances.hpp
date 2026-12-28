#pragma once

#include <cmath>

namespace vtel {

inline bool nearly_equal(double actual, double expected, double abs_tol, double rel_tol = 1e-6) {
    const double scale = std::fabs(actual) > std::fabs(expected) ? std::fabs(actual) : std::fabs(expected);
    return std::fabs(actual - expected) <= abs_tol + rel_tol * scale;
}

}  // namespace vtel
