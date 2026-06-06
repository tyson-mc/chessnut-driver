// MoveDetector.cpp -- see MoveDetector.h for the design rationale.

#include "chess/MoveDetector.h"

#include <cctype>
#include <cstdlib>

MoveDetector::MoveDetector() { reset(); }

void MoveDetector::reset() {
    history_.clear();
    history_.push_back(Position::startingPosition());
}

void MoveDetector::resetFrom(const std::string &placement, bool whiteToMove) {
    history_.clear();
    history_.push_back(Position::fromPlacement(placement, whiteToMove));
}

std::string MoveDetector::currentFullFen() const {
    return history_.back().fullFen();
}

std::string MoveDetector::currentPlacement() const {
    return history_.back().placement();
}

bool MoveDetector::whiteToMove() const {
    return history_.back().whiteToMove();
}

void MoveDetector::parseGrid(const std::string &placement, char grid[8][8]) {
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
        } else if (std::isdigit(static_cast<unsigned char>(ch))) {
            c += ch - '0';
        } else {
            if (r < 8 && c < 8) {
                grid[r][c] = ch;
            }
            ++c;
        }
    }
}

MoveDetector::Decision
MoveDetector::onStableFrame(const std::string &placement) const {
    Decision d;

    // No change since the current position?
    if (placement == history_.back().placement()) {
        d.type = Type::None;
        return d;
    }

    // Takeback? Scan backwards through history for a position whose placement
    // matches. The nearest match wins (fewest takebacks). PURE: we only
    // *measure* the unwind depth here; commit() performs the actual resize.
    for (int i = static_cast<int>(history_.size()) - 2; i >= 0; --i) {
        if (history_[i].placement() == placement) {
            int count = static_cast<int>(history_.size()) - 1 - i;
            d.type = Type::Takeback;
            d.count = count;
            return d;
        }
    }

    // Otherwise it should be a forward move from the current position.
    Move m;
    if (deduceMove(placement, m)) {
        Position next = history_.back();
        next.applyMove(m);
        // Sanity: the move we deduced must actually reproduce the observed
        // placement. If not, we are out of sync.
        if (next.placement() == placement) {
            d.type = Type::Move;
            d.uci = m.uci();
            d.move = m;  // hand back the resolved move so commit() needs no
                         // stashed state to apply it.
            return d;
        }
    }

    d.type = Type::Unknown;
    return d;
}

void MoveDetector::commit(const Decision &d) {
    switch (d.type) {
    case Type::Move: {
        // Apply the resolved move the decision carries, against the CURRENT
        // committed position. Pure function of (history) + (decision): no
        // stashed state, nothing to desync.
        Position next = history_.back();
        next.applyMove(d.move);
        history_.push_back(next);
        break;
    }
    case Type::Takeback: {
        // Unwind by count, clamped so a stale/over-large count can never
        // underflow the stack (the starting position always remains).
        int newSize = static_cast<int>(history_.size()) - d.count;
        if (newSize < 1) {
            newSize = 1;
        }
        history_.resize(static_cast<std::size_t>(newSize));
        break;
    }
    case Type::None:
    case Type::Unknown:
        // Nothing to apply.
        break;
    }
}

bool MoveDetector::deduceMove(const std::string &newPlacement, Move &out) const {
    const Position &cur = history_.back();
    char now[8][8];
    parseGrid(newPlacement, now);

    // Classify every changed square relative to the current position.
    struct Sq {
        int r, c;
        char prev, next;
    };
    std::vector<Sq> disappeared;  // own piece -> empty
    std::vector<Sq> appeared;     // -> own piece (from empty or enemy)
    std::vector<Sq> enemyRemoved; // enemy piece -> empty (en-passant victim)

    const bool white = cur.whiteToMove();
    auto isOwn = [&](char p) {
        return white ? Position::isWhitePiece(p) : Position::isBlackPiece(p);
    };
    auto isEnemy = [&](char p) {
        return white ? Position::isBlackPiece(p) : Position::isWhitePiece(p);
    };

    for (int r = 0; r < 8; ++r) {
        for (int c = 0; c < 8; ++c) {
            char prev = cur.at(r, c);
            char next = now[r][c];
            if (prev == next) {
                continue;
            }
            if (isOwn(prev) && next == 0) {
                disappeared.push_back({r, c, prev, next});
            } else if (isOwn(next)) {
                appeared.push_back({r, c, prev, next});
            } else if (isEnemy(prev) && next == 0) {
                enemyRemoved.push_back({r, c, prev, next});
            } else {
                // An enemy piece appearing, or other oddity: not a legal change
                // for the side to move. Bail.
                return false;
            }
        }
    }

    // --- Castling: king + rook both moved. ---
    if (disappeared.size() == 2 && appeared.size() == 2 && enemyRemoved.empty()) {
        // Find the king among the vanished squares.
        const Sq *kingFrom = nullptr;
        for (const auto &s : disappeared) {
            if (std::tolower(static_cast<unsigned char>(s.prev)) == 'k') {
                kingFrom = &s;
            }
        }
        const Sq *kingTo = nullptr;
        for (const auto &s : appeared) {
            if (std::tolower(static_cast<unsigned char>(s.next)) == 'k') {
                kingTo = &s;
            }
        }
        if (kingFrom && kingTo && std::abs(kingTo->c - kingFrom->c) == 2) {
            out.fromR = kingFrom->r;
            out.fromC = kingFrom->c;
            out.toR = kingTo->r;
            out.toC = kingTo->c;
            out.promo = 0;
            return true;
        }
        return false;
    }

    // --- En passant: own pawn moved diagonally to an empty square, capturing
    //     an enemy pawn that sat beside it. ---
    if (disappeared.size() == 1 && appeared.size() == 1 &&
        enemyRemoved.size() == 1) {
        const Sq &from = disappeared[0];
        const Sq &to = appeared[0];
        bool fromPawn =
            std::tolower(static_cast<unsigned char>(from.prev)) == 'p';
        bool toEmptyBefore = (to.prev == 0);
        bool diagonal = (from.c != to.c);
        if (fromPawn && toEmptyBefore && diagonal && cur.epValid() &&
            to.r == cur.epRow() && to.c == cur.epCol()) {
            out.fromR = from.r;
            out.fromC = from.c;
            out.toR = to.r;
            out.toC = to.c;
            out.promo = 0;
            return true;
        }
        return false;
    }

    // --- Normal move or capture (possibly promotion). ---
    if (disappeared.size() == 1 && appeared.size() == 1 && enemyRemoved.empty()) {
        const Sq &from = disappeared[0];
        const Sq &to = appeared[0];
        out.fromR = from.r;
        out.fromC = from.c;
        out.toR = to.r;
        out.toC = to.c;
        out.promo = 0;

        bool fromPawn =
            std::tolower(static_cast<unsigned char>(from.prev)) == 'p';
        int lastRank = white ? 0 : 7; // rank 8 for white, rank 1 for black
        if (fromPawn && to.r == lastRank) {
            // The piece that appeared tells us the promotion choice.
            out.promo = static_cast<char>(
                std::tolower(static_cast<unsigned char>(to.next)));
        }
        return true;
    }

    return false;
}
