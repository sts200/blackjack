#pragma once
// ---------------------------------------------------------------- strategy chart
//
// Basic strategy for this game's rules: 6 decks, dealer stands on soft 17,
// double on any two cards, double after split, no surrender.
// Columns are the dealer's upcard: 2 3 4 5 6 7 8 9 10 A.

#include <string>

namespace strategy {
struct Row {
    const char* label;
    const char* moves[10];
};
// H hit, S stand, D double (else hit), Ds double (else stand), P split
inline const Row kHard[] = {
    {"17+", {"S", "S", "S", "S", "S", "S", "S", "S", "S", "S"}},
    {"16", {"S", "S", "S", "S", "S", "H", "H", "H", "H", "H"}},
    {"15", {"S", "S", "S", "S", "S", "H", "H", "H", "H", "H"}},
    {"14", {"S", "S", "S", "S", "S", "H", "H", "H", "H", "H"}},
    {"13", {"S", "S", "S", "S", "S", "H", "H", "H", "H", "H"}},
    {"12", {"H", "H", "S", "S", "S", "H", "H", "H", "H", "H"}},
    {"11", {"D", "D", "D", "D", "D", "D", "D", "D", "D", "H"}},
    {"10", {"D", "D", "D", "D", "D", "D", "D", "D", "H", "H"}},
    {"9", {"H", "D", "D", "D", "D", "H", "H", "H", "H", "H"}},
    {"5–8", {"H", "H", "H", "H", "H", "H", "H", "H", "H", "H"}},
};
inline const Row kSoft[] = {
    {"A,9", {"S", "S", "S", "S", "S", "S", "S", "S", "S", "S"}},
    {"A,8", {"S", "S", "S", "S", "S", "S", "S", "S", "S", "S"}},
    {"A,7", {"S", "Ds", "Ds", "Ds", "Ds", "S", "S", "H", "H", "H"}},
    {"A,6", {"H", "D", "D", "D", "D", "H", "H", "H", "H", "H"}},
    {"A,5", {"H", "H", "D", "D", "D", "H", "H", "H", "H", "H"}},
    {"A,4", {"H", "H", "D", "D", "D", "H", "H", "H", "H", "H"}},
    {"A,3", {"H", "H", "H", "D", "D", "H", "H", "H", "H", "H"}},
    {"A,2", {"H", "H", "H", "D", "D", "H", "H", "H", "H", "H"}},
};
inline const Row kPairs[] = {
    {"A,A", {"P", "P", "P", "P", "P", "P", "P", "P", "P", "P"}},
    {"10,10", {"S", "S", "S", "S", "S", "S", "S", "S", "S", "S"}},
    {"9,9", {"P", "P", "P", "P", "P", "S", "P", "P", "S", "S"}},
    {"8,8", {"P", "P", "P", "P", "P", "P", "P", "P", "P", "P"}},
    {"7,7", {"P", "P", "P", "P", "P", "P", "H", "H", "H", "H"}},
    {"6,6", {"P", "P", "P", "P", "P", "H", "H", "H", "H", "H"}},
    {"5,5", {"D", "D", "D", "D", "D", "D", "D", "D", "H", "H"}},
    {"4,4", {"H", "H", "H", "P", "P", "H", "H", "H", "H", "H"}},
    {"3,3", {"P", "P", "P", "P", "P", "P", "H", "H", "H", "H"}},
    {"2,2", {"P", "P", "P", "P", "P", "P", "H", "H", "H", "H"}},
};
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
