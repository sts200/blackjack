#include "model/strategy.h"

#include <algorithm>
#include <cstddef>

namespace strategy {

const char* const kUpcards[kColumns] = {"2", "3", "4", "5", "6", "7", "8", "9", "10", "A"};

namespace {

// The charts with no surrender; chart() adds the surrender plays.
struct Row {
    const char* label;
    const char* moves[kColumns];
};
const Row kHard[] = {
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
const Row kSoft[] = {
    {"A,9", {"S", "S", "S", "S", "S", "S", "S", "S", "S", "S"}},
    {"A,8", {"S", "S", "S", "S", "S", "S", "S", "S", "S", "S"}},
    {"A,7", {"S", "Ds", "Ds", "Ds", "Ds", "S", "S", "H", "H", "H"}},
    {"A,6", {"H", "D", "D", "D", "D", "H", "H", "H", "H", "H"}},
    {"A,5", {"H", "H", "D", "D", "D", "H", "H", "H", "H", "H"}},
    {"A,4", {"H", "H", "D", "D", "D", "H", "H", "H", "H", "H"}},
    {"A,3", {"H", "H", "H", "D", "D", "H", "H", "H", "H", "H"}},
    {"A,2", {"H", "H", "H", "D", "D", "H", "H", "H", "H", "H"}},
};
const Row kPairs[] = {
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

ChartRow from(const Row& r, int lo = 0, int hi = 0, const char* label = nullptr) {
    ChartRow c{label ? label : r.label, {}, lo, hi};
    for (int i = 0; i < kColumns; ++i) c.moves[i] = r.moves[i];
    return c;
}

int hard_index(const std::vector<ChartRow>& hard, int total) {
    for (size_t i = 0; i < hard.size(); ++i)
        if (total >= hard[i].lo && total <= hard[i].hi) return static_cast<int>(i);
    return static_cast<int>(hard.size()) - 1;
}

int value10(const Card& c) { return std::min(c.rank, 10); }

bool is_pair(const Hand& hand) { return hand.size() == 2 && value10(hand[0]) == value10(hand[1]); }

}  // namespace

Chart chart(SurrenderRule rule) {
    Chart ch;
    std::vector<ChartRow>& hard = ch.hard;
    if (rule == SurrenderRule::Early) {  // 17 and 18+ play differently vs A
        hard.push_back(from(kHard[0], 18, 21, "18+"));
        hard.push_back(from(kHard[0], 17, 17, "17"));
    } else {
        hard.push_back(from(kHard[0], 17, 21));
    }
    for (int i = 1; i <= 8; ++i) hard.push_back(from(kHard[i], 17 - i, 17 - i));  // 16 … 9
    if (rule == SurrenderRule::Early) {  // 5–7 surrender vs A, 8 doesn't
        hard.push_back(from(kHard[9], 8, 8, "8"));
        hard.push_back(from(kHard[9], 4, 7, "5–7"));
    } else {
        hard.push_back(from(kHard[9], 4, 8));
    }
    for (const Row& r : kSoft) ch.soft.push_back(from(r));
    for (const Row& r : kPairs) ch.pairs.push_back(from(r));

    auto hard_row = [&](int total) -> ChartRow& { return hard[hard_index(hard, total)]; };
    const int c9 = 7, c10 = 8, cA = 9;  // dealer up card columns
    if (rule != SurrenderRule::Off) {  // late surrender (6 decks, S17)
        hard_row(16).moves[c9] = hard_row(16).moves[c10] = hard_row(16).moves[cA] = "Rh";
        hard_row(15).moves[c10] = "Rh";
    }
    if (rule == SurrenderRule::Early) {  // early surrender adds plays vs 10 and A
        for (int t : {14, 15, 16}) hard_row(t).moves[c10] = "Rh";
        for (int t : {5, 12, 13, 14, 15, 16}) hard_row(t).moves[cA] = "Rh";
        hard_row(17).moves[cA] = "Rs";
        // pairs rows: A,A 10s 9s 8s 7s 6s 5s 4s 3s 2s
        ch.pairs[3].moves[c10] = ch.pairs[3].moves[cA] = "Rp";  // 8,8
        ch.pairs[4].moves[c10] = ch.pairs[4].moves[cA] = "Rh";  // 7,7
        ch.pairs[5].moves[cA] = "Rh";                           // 6,6
        ch.pairs[8].moves[cA] = "Rh";                           // 3,3
    }
    return ch;
}

int upcard_column(const Card& up) { return up.rank == 1 ? 9 : value10(up) - 2; }

Cell locate(const Chart& chart, const Hand& hand, const Card& up, bool pairs) {
    Cell cell;
    HandValue v = evaluate(hand);
    if (pairs && is_pair(hand)) {
        cell.table = Cell::Table::Pairs;
        cell.row = hand[0].rank == 1 ? 0 : 11 - value10(hand[0]);
    } else if (v.soft && v.total >= 13 && v.total <= 20) {
        cell.table = Cell::Table::Soft;
        cell.row = 20 - v.total;
    } else if (v.total <= 21) {
        cell.table = Cell::Table::Hard;
        cell.row = hard_index(chart.hard, v.total);
    } else {
        return cell;  // bust: nowhere in the chart
    }
    cell.col = upcard_column(up);
    return cell;
}

std::string advice(const Chart& chart, const Hand& hand, const Card& up, bool pairs) {
    Cell c = locate(chart, hand, up, pairs);
    const std::vector<ChartRow>* rows = c.table == Cell::Table::Hard    ? &chart.hard
                                        : c.table == Cell::Table::Soft  ? &chart.soft
                                        : c.table == Cell::Table::Pairs ? &chart.pairs
                                                                        : nullptr;
    if (!rows) return "";
    return (*rows)[c.row].moves[c.col];
}

const char* action_name(Action a) {
    switch (a) {
        case Action::Hit: return "Hit";
        case Action::Stand: return "Stand";
        case Action::Double: return "Double";
        case Action::Split: return "Split";
        case Action::Surrender: return "Surrender";
    }
    return "";
}

Action best_action(const Chart& chart, const Hand& hand, const Card& up, Allowed allowed) {
    std::string m = advice(chart, hand, up);
    if (m == "Rp" && allowed.surrender) return Action::Surrender;
    if ((m == "P" || m == "Rp") && allowed.split) return Action::Split;
    if (m == "P" || m == "Rp") {  // a pair that can't be split: play it by its total
        HandValue v = evaluate(hand);
        if (v.soft && v.total == 12) return Action::Hit;  // A,A: not in the soft chart
        m = advice(chart, hand, up, false);
    }
    if (m == "S") return Action::Stand;
    if (m == "D") return allowed.double_down ? Action::Double : Action::Hit;
    if (m == "Ds") return allowed.double_down ? Action::Double : Action::Stand;
    if (m == "Rh") return allowed.surrender ? Action::Surrender : Action::Hit;
    if (m == "Rs") return allowed.surrender ? Action::Surrender : Action::Stand;
    if (m == "") return Action::Stand;  // bust: nothing to decide
    return Action::Hit;
}

std::string hand_name(const Hand& hand) {
    if (is_pair(hand)) {
        std::string c = hand[0].rank == 1 ? "A" : std::to_string(value10(hand[0]));
        return c + "," + c;
    }
    HandValue v = evaluate(hand);
    return (v.soft ? "Soft " : "Hard ") + std::to_string(v.total);
}

const char* upcard_name(const Card& up) { return kUpcards[upcard_column(up)]; }

}  // namespace strategy
