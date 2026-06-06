// HintLeds.h
//
// Pure helper that turns (committed placement, raw board frame, the set of
// booked continuations from scid) into the squares the board should light as
// an ADVISORY mainline/variation hint.
//
// WHY THIS IS SEPARATE FROM LedController
// ---------------------------------------
// LedController is deliberately "dumb": it diffs two placement strings and
// pushes the differing squares to the board, with no chess knowledge. The
// mainline-hint feature needs a little more understanding -- "is exactly one
// own piece lifted, and from which square?" -- plus knowledge of the booked
// continuations. Keeping that here leaves LedController trivially testable and
// puts the single "does this board state make sense to hint?" decision in one
// named place.
//
// THE RULE (mirrors the agreed UX)
// --------------------------------
//   - Nothing lifted (raw == committed): hint the MAINLINE next move's
//     from + to squares. (Mainline move is hints[0].)
//   - Exactly one own square lifted, nothing else disturbed: hint the TARGET
//     of every booked continuation whose move ORIGINATES from that lifted
//     square (mainline target if the mainline move starts there, plus any
//     variation targets from the same square). The lifted source itself is
//     also lit so the player sees the anchor.
//   - Anything else (two pieces lifted, a piece already placed, a capture
//     square changed, board otherwise not matching one of the two clean
//     states): NO hint -> caller falls back to LedController's plain diff.
//
// "Own piece" depends on whose turn it is, which the caller supplies via
// whiteToMove (the side that is on move in the committed position == the side
// that may lift a piece to move next).
//
// BOARD CONVENTION: same as the rest of the driver. Placement-only FEN, row 0
// = rank 8, col 0 = file a.

#ifndef DRIVER_HINT_LEDS_H
#define DRIVER_HINT_LEDS_H

#include <string>
#include <vector>

struct HintResult {
    bool hint = false;                 // false -> caller uses plain diff
    std::vector<std::string> squares;  // squares to light when hint == true
};

// hints: booked continuations as UCI ("e2e4", "e7e8q", ...), MAINLINE FIRST.
// May be empty (no booked moves / end of line) -> result.hint == false.
HintResult computeHintLeds(const std::string &committed,
                           const std::string &raw,
                           bool whiteToMove,
                           const std::vector<std::string> &hints);

#endif // DRIVER_HINT_LEDS_H
