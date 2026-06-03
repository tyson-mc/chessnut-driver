// MoveDetector.h
//
// The brain. Turns a stream of STABLE placement frames (post-debounce) into
// move / takeback decisions, and maintains the authoritative game state.
//
// HOW IT DEDUCES A MOVE
// ---------------------
// It keeps the current full Position. When a new stable placement arrives it
// first asks "is this a position we were at before?" -- if so, the player
// physically reversed one or more moves: a TAKEBACK. Otherwise it diffs the
// new placement against the current position and classifies the change:
//
//   - one own piece vanished, one own piece appeared      -> normal move
//     (capture if the destination held an enemy; promotion if a pawn reached
//      the last rank and a different piece type appeared)
//   - own pawn vanished + own pawn appeared on the ep
//     target + an enemy pawn vanished beside it           -> en passant
//   - king + rook both vanished and reappeared, king
//     moved two files                                     -> castling
//
// Because the PRIOR position is authoritative (we know whose turn it is and
// where everything was), this diff is unambiguous -- no move generation needed.
//
// HISTORY + TAKEBACK
// ------------------
// Every applied move pushes the resulting Position onto a stack. A takeback is
// detected by matching the new placement against an earlier stack entry; the
// stack is unwound to that point, restoring the exact prior state (including
// castling rights and ep target, which is why full Positions are stored, not
// just placement strings).

#ifndef DRIVER_MOVE_DETECTOR_H
#define DRIVER_MOVE_DETECTOR_H

#include "chess/Position.h"

#include <string>
#include <vector>

class MoveDetector {
  public:
    enum class Type {
        None,     // placement unchanged; nothing to report
        Move,     // a normal/capture/castle/ep/promotion move (see uci)
        Takeback, // one or more moves were physically reversed (see count)
        Unknown   // could not classify (out of sync); caller should resync
    };

    struct Decision {
        Type type = Type::None;
        std::string uci;  // set when type == Move
        int count = 0;    // number of takebacks when type == Takeback
    };

    MoveDetector();

    // Seed the game at the standard starting position.
    void reset();

    // Seed from an arbitrary placement (e.g. board was set up mid-game).
    void resetFrom(const std::string &placement, bool whiteToMove);

    // Feed the next STABLE placement frame. Returns what happened.
    Decision onStableFrame(const std::string &placement);

    // The current full FEN, for scid's getposition.
    std::string currentFullFen() const;

    // The current placement, for diagnostics/tests.
    std::string currentPlacement() const;

  private:
    // Attempt to deduce a single move from cur -> newPlacement. Returns true
    // and fills out on success.
    bool deduceMove(const std::string &newPlacement, Move &out) const;

    // Parse a placement FEN into an 8x8 grid (0 = empty).
    static void parseGrid(const std::string &placement, char grid[8][8]);

    std::vector<Position> history_; // history_.back() is the current position
};

#endif // DRIVER_MOVE_DETECTOR_H
