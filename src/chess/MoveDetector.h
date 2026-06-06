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
        std::string uci;  // set when type == Move (for scid + logging)
        int count = 0;    // number of takebacks when type == Takeback
        Move move;        // set when type == Move: the resolved move. Makes the
                          // Decision a complete, self-contained instruction that
                          // commit() can apply with no detector-side stashed
                          // state -- the least-coupled contract, which matters
                          // for supporting other boards later.
    };

    MoveDetector();

    // Seed the game at the standard starting position.
    void reset();

    // Seed from an arbitrary placement (e.g. board was set up mid-game).
    void resetFrom(const std::string &placement, bool whiteToMove);

    // Deduce what the next STABLE placement frame MEANS. PURE: it computes a
    // Decision and mutates nothing. The diff is taken against the current
    // committed position (history_.back()), so repeated calls with different
    // candidate frames are independent and safe -- a rejected move never
    // advances the game. Advance only by passing the returned Decision to
    // commit().
    Decision onStableFrame(const std::string &placement) const;

    // Apply a Decision previously returned by onStableFrame:
    //   Move     -> push the resolved position onto the history.
    //   Takeback -> unwind the history by count.
    //   None /   -> no-op (nothing to apply).
    //   Unknown
    // Pure function of (current history) + (the decision handed back): the
    // detector keeps NO cross-call pending state, so there is nothing to
    // desync. REJECTING a move is simply "never call commit" -- the detector
    // never moved, so there is nothing to roll back.
    void commit(const Decision &d);

    // The current full FEN, for scid's getposition.
    std::string currentFullFen() const;

    // The current placement, for diagnostics/tests.
    std::string currentPlacement() const;

    // Whose turn it is in the current committed position. Needed by the LED
    // hint logic to tell which pieces are "own" (liftable to move next).
    bool whiteToMove() const;

  private:
    // Attempt to deduce a single move from cur -> newPlacement. Returns true
    // and fills out on success.
    bool deduceMove(const std::string &newPlacement, Move &out) const;

    // Parse a placement FEN into an 8x8 grid (0 = empty).
    static void parseGrid(const std::string &placement, char grid[8][8]);

    std::vector<Position> history_; // history_.back() is the current position
};

#endif // DRIVER_MOVE_DETECTOR_H
