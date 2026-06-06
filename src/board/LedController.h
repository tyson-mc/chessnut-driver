// LedController.h
//
// Live LED feedback for the physical board, driven by RAW (pre-debounce)
// frames.
//
// THE ONE RULE
// ------------
// Light every square whose contents differ from the last COMMITTED position.
// That single rule produces all the behaviour we want, with no per-move-type
// special-casing:
//
//   - Lift a piece            -> its source square now differs -> lights.
//   - Place it back home       -> nothing differs -> all clear.
//   - Place on a target        -> source (empty) + target (filled) light.
//   - Capture                  -> source + target light (target = captured sq).
//   - En passant               -> source + target + the captured pawn's square.
//   - Castling                 -> all four changed squares light.
//   - Bumped/knocked a piece   -> that square lights, showing what to restore.
//
// Because the lit set is exactly "board minus committed position", the player
// can always restore the game state by clearing every lit square back to how
// it was -- without looking at a screen.
//
// COMMITTED POSITION
// ------------------
// "Committed" = the position scid has accepted: the detector's current
// position. main pushes it here via setCommittedPlacement() right after the
// detector advances on a legal move or a takeback. Until that happens the
// reference does not move, so:
//
//   - A legal move:  board == new committed position -> diff empty -> LEDs off.
//   - An illegal /   board still differs from the (unchanged) committed
//     incomplete move position -> squares stay lit. (Exactly the "move was
//                    never committed" indication we want.)
//
// COUPLING
// --------
// This class knows nothing about MoveDetector or the debouncer. It takes raw
// placement strings and a board to light. That keeps it trivially unit-
// testable with plain FEN strings and a fake/null board.

#ifndef DRIVER_LED_CONTROLLER_H
#define DRIVER_LED_CONTROLLER_H

#include <functional>
#include <string>
#include <vector>

class LedSink;

class LedController {
  public:
    // `board` may be null (e.g. a board with no LED support, or the fake
    // build): every method then becomes a no-op so the same wiring compiles
    // and runs without hardware. The pointer is non-owning; the caller keeps
    // the board alive. Taking a LedSink* (not a concrete board) means this
    // works with any present or future board that supports LEDs.
    explicit LedController(LedSink *board);

    // Set the reference position to diff against (placement-only FEN). Call
    // once at startup with the initial position, then again after every
    // committed move/takeback. Updating the reference re-renders the LEDs
    // against the current board the next time onRawFrame() is called; it does
    // not by itself change what is lit.
    void setCommittedPlacement(const std::string &placement);

    // Feed one raw placement frame. Recomputes the lit set (every square that
    // differs from the committed placement) and pushes it to the board. Cheap
    // and idempotent: identical input produces identical output, so calling it
    // every frame is fine.
    void onRawFrame(const std::string &placement);

    // Turn all LEDs off and forget any lit state. Does not change the
    // committed placement.
    void clear();

    // ENGINE-PLAY OVERLAY
    // -------------------
    // While a target is set, onRawFrame() lights EXACTLY these squares (the
    // announced engine move's from/to) and IGNORES the committed-vs-raw diff.
    // The board shows where the piece must go and keeps showing it regardless
    // of what the player does -- a wrong placement does not change the lit set.
    // That is the "no, put it HERE" reject behaviour for the opponent's move.
    // Call clearTarget() (after the move is confirmed) to resume the normal
    // diff rule; the next onRawFrame then renders against committed_ again.
    void setTargetSquares(const std::vector<std::string> &squares);
    void clearTarget();

    // ADVISORY HINT MODE (analysis: guide through a loaded game)
    // ----------------------------------------------------------
    // Unlike the engine target overlay (which HOLDS a fixed set and ignores
    // the board -- a reject), a hint is RECOMPUTED on every raw frame, because
    // what to light depends on which piece is currently lifted. The chess
    // logic for that lives outside this class (see chess/HintLeds.h); the
    // caller supplies it as a function that maps a raw frame to "light these"
    // or "no hint -> use the plain diff".
    //
    // While a hint provider is set, onRawFrame() consults it first: if it
    // returns hint==true, those squares are lit; otherwise the normal
    // committed-vs-raw diff is used. Pass nullptr to disable hinting and return
    // to pure diff behaviour.
    struct HintLeds {
        bool hint = false;
        std::vector<std::string> squares;
    };
    using HintProvider =
        std::function<HintLeds(const std::string &rawPlacement)>;
    void setHintProvider(HintProvider provider);
    void clearHintProvider();

  private:
    // Parse a placement-only FEN into an 8x8 grid (0 = empty). row 0 = rank 8,
    // col 0 = file a -- the same convention used across the driver.
    static void parseGrid(const std::string &placement, char grid[8][8]);

    // Convert grid (row,col) to an algebraic square name ("e4").
    static std::string squareName(int row, int col);

    // Compute the squares where `placement` differs from committed_.
    std::vector<std::string> diffSquares(const std::string &placement) const;

    LedSink *board_;            // non-owning; may be null
    std::string committed_;     // reference placement to diff against
    std::vector<std::string> lit_; // squares currently lit (to avoid redundant
                                    // SDK calls when nothing changed)

    // Engine-play overlay: when active, the lit set is target_ (the announced
    // engine move) instead of the committed-vs-raw diff. Empty/inactive by
    // default, so normal play and analysis are unaffected.
    std::vector<std::string> target_;
    bool haveTarget_ = false;

    // Advisory hint provider; null = disabled (pure diff behaviour).
    HintProvider hintProvider_;
};

#endif // DRIVER_LED_CONTROLLER_H
