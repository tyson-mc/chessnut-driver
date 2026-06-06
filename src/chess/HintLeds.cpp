// HintLeds.cpp -- see HintLeds.h for the design rationale.

#include "chess/HintLeds.h"

#include <array>
#include <cctype>

namespace {

using Grid = std::array<std::array<char, 8>, 8>;

Grid parseGrid(const std::string &placement) {
    Grid g{};
    for (auto &row : g) {
        row.fill(0);
    }
    int r = 0, c = 0;
    for (char ch : placement) {
        if (ch == '/') {
            ++r;
            c = 0;
        } else if (ch >= '1' && ch <= '8') {
            c += ch - '0';
        } else {
            if (r < 8 && c < 8) {
                g[r][c] = ch;
            }
            ++c;
        }
    }
    return g;
}

bool isWhite(char p) {
    return p != 0 && std::isupper(static_cast<unsigned char>(p)) != 0;
}
bool isBlack(char p) {
    return p != 0 && std::islower(static_cast<unsigned char>(p)) != 0;
}

// "e4" <-> (row,col): col 0 = file a, row 0 = rank 8.
std::string squareName(int row, int col) {
    return std::string{static_cast<char>('a' + col),
                       static_cast<char>('8' - row)};
}

} // namespace

HintResult computeHintLeds(const std::string &committed,
                           const std::string &raw,
                           bool whiteToMove,
                           const std::vector<std::string> &hints) {
    HintResult out;

    // No booked continuations (end of line, or scid sent nothing): no hint.
    if (hints.empty() || committed.empty()) {
        return out;
    }

    Grid ref = parseGrid(committed);
    Grid cur = parseGrid(raw);

    // Classify the difference between the committed reference and the raw
    // board. We are looking for one of two clean states:
    //   (a) identical                       -> nothing lifted
    //   (b) exactly one OWN piece removed,   -> that one square is "lifted"
    //       and NOTHING else changed
    // Anything else -> no hint (caller falls back to plain diff).
    int liftedR = -1, liftedC = -1;
    int ownRemoved = 0;
    int otherChanges = 0;

    for (int r = 0; r < 8; ++r) {
        for (int c = 0; c < 8; ++c) {
            char a = ref[r][c];
            char b = cur[r][c];
            if (a == b) {
                continue;
            }
            const bool ownHere =
                whiteToMove ? isWhite(a) : isBlack(a);
            if (ownHere && b == 0) {
                // An own piece that is now gone: a candidate "lifted" square.
                ++ownRemoved;
                liftedR = r;
                liftedC = c;
            } else {
                // Any other kind of change (own piece moved/added, enemy
                // changed, a square filled): not a clean resting/lift state.
                ++otherChanges;
            }
        }
    }

    if (otherChanges != 0) {
        return out; // board is mid-something-ambiguous -> plain diff
    }

    if (ownRemoved == 0) {
        // Nothing lifted: hint the MAINLINE next move (hints[0]) from + to.
        const std::string &m = hints.front();
        if (m.size() >= 4) {
            out.hint = true;
            out.squares.push_back(m.substr(0, 2));
            out.squares.push_back(m.substr(2, 2));
        }
        return out;
    }

    if (ownRemoved == 1) {
        // Exactly one own piece lifted: hint the targets of every booked
        // continuation that ORIGINATES from the lifted square, plus the lifted
        // square itself as the anchor.
        const std::string lifted = squareName(liftedR, liftedC);
        out.squares.push_back(lifted);
        bool any = false;
        for (const std::string &m : hints) {
            if (m.size() >= 4 && m.substr(0, 2) == lifted) {
                out.squares.push_back(m.substr(2, 2));
                any = true;
            }
        }
        if (any) {
            out.hint = true;
            return out;
        }
        // Lifted a piece with no booked continuation from here: this is free
        // exploration -> let plain diff show it.
        out.squares.clear();
        return out;
    }

    // ownRemoved >= 2 (two pieces lifted): ambiguous -> plain diff.
    return out;
}
