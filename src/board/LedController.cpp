// LedController.cpp -- see LedController.h for the design rationale.

#include "board/LedController.h"

#include "board/LedSink.h"

#include <algorithm>

LedController::LedController(LedSink *board) : board_(board) {}

void LedController::parseGrid(const std::string &placement, char grid[8][8]) {
    for (int r = 0; r < 8; ++r) {
        for (int c = 0; c < 8; ++c) {
            grid[r][c] = 0;
        }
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
                grid[r][c] = ch;
            }
            ++c;
        }
    }
}

std::string LedController::squareName(int row, int col) {
    // col 0 = file a; row 0 = rank 8.
    char file = static_cast<char>('a' + col);
    char rank = static_cast<char>('8' - row);
    return std::string{file, rank};
}

std::vector<std::string>
LedController::diffSquares(const std::string &placement) const {
    std::vector<std::string> squares;

    // An empty committed reference means "diff against nothing": light
    // whatever is on the board would be noisy, so treat it as no diff. In
    // practice main always seeds the committed placement at startup.
    if (committed_.empty()) {
        return squares;
    }

    char cur[8][8];
    char ref[8][8];
    parseGrid(placement, cur);
    parseGrid(committed_, ref);

    for (int r = 0; r < 8; ++r) {
        for (int c = 0; c < 8; ++c) {
            if (cur[r][c] != ref[r][c]) {
                squares.push_back(squareName(r, c));
            }
        }
    }
    return squares;
}

void LedController::setCommittedPlacement(const std::string &placement) {
    committed_ = placement;
}

void LedController::onRawFrame(const std::string &placement) {
    std::vector<std::string> squares = diffSquares(placement);

    // Skip the SDK call if the lit set is unchanged. Sorting makes the
    // comparison order-independent (diffSquares already produces a stable
    // row-major order, but this is cheap insurance).
    std::sort(squares.begin(), squares.end());
    if (squares == lit_) {
        return;
    }
    lit_ = squares;

    if (board_ != nullptr) {
        board_->setLedSquares(lit_);
    }
}

void LedController::clear() {
    lit_.clear();
    if (board_ != nullptr) {
        board_->clearLeds();
    }
}
