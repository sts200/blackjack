#pragma once
// Colours for the moves in the basic strategy chart (see model/strategy.h).

#include <string>

namespace strategy {
struct Colour {
    double r, g, b;
};
struct Style {
    Colour fill, text;
};
inline Style style(const std::string& m) {
    if (m == "S") return {{0.93, 0.78, 0.26}, {0.12, 0.10, 0.05}};
    if (!m.empty() && m[0] == 'R') return {{0.86, 0.86, 0.88}, {0.15, 0.15, 0.18}};  // surrender
    if (m == "D" || m == "Ds") return {{0.22, 0.48, 0.80}, {1, 1, 1}};
    if (m == "P") return {{0.30, 0.62, 0.36}, {1, 1, 1}};
    return {{0.74, 0.24, 0.24}, {1, 1, 1}};  // H
}
}  // namespace strategy
