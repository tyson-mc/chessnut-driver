// Position.h
//
// Full chess game state -- everything a placement-only board frame CANNOT tell
// you, which the driver must track itself: whose turn it is, castling rights,
// the en-passant target, and the move clocks.
//
// WHY THE DRIVER NEEDS THIS
// -------------------------
// The board reports only piece placement ("rnbqkbnr/..."). But:
//   - To deduce a move from two placements you must know whose turn it is
//     (which pieces are "ours").
//   - scid's getposition wants a FULL fen (placement + side + castling + ep +
//     clocks). Only by tracking state across moves can we produce it.
//   - Castling rights and the ep target are needed to recognise castling and
//     en-passant correctly.
//
// So Position holds the authoritative game state. The MoveDetector applies each
// deduced move to a Position, which keeps all of this current.
//
// BOARD CONVENTION (matches board_sim.cpp)
//   board[row][col], row 0 = rank 8, row 7 = rank 1, col 0 = file a, col 7 = h.
//   A square holds a FEN letter (PNBRQK / pnbrqk) or 0 for empty.

#ifndef DRIVER_POSITION_H
#define DRIVER_POSITION_H

#include <array>
#include <cstdint>
#include <string>

struct Move {
    int fromR = 0, fromC = 0;
    int toR = 0, toC = 0;
    char promo = 0; // lowercase q/r/b/n if a promotion, else 0

    std::string uci() const;
};

class Position {
  public:
    // Construct the standard chess starting position (white to move, full
    // castling rights).
    static Position startingPosition();

    // Build from a placement-only FEN, assuming standard metadata: the given
    // side to move, full castling rights filtered to what's actually possible,
    // no ep target, clocks reset. Used to seed a game from the physical board.
    static Position fromPlacement(const std::string &placement, bool whiteToMove);

    // The placement-only FEN (first field): what the board reports.
    std::string placement() const;

    // The full FEN (all six fields): what scid's getposition expects.
    std::string fullFen() const;

    // Apply a move, updating board, side to move, castling rights, ep target,
    // and clocks. The move's capture/ep/castle nature is derived from the
    // current board state, so only from/to/promo need be set.
    void applyMove(const Move &m);

    // Accessors used by the detector.
    char at(int r, int c) const { return board_[r][c]; }
    bool whiteToMove() const { return whiteToMove_; }
    bool epValid() const { return epR_ >= 0; }
    int epRow() const { return epR_; }
    int epCol() const { return epC_; }

    // Is the piece at (r,c) owned by the side currently to move?
    bool isOwnPiece(int r, int c) const;
    bool isEnemyPiece(int r, int c) const;

    static bool isWhitePiece(char p);
    static bool isBlackPiece(char p);

  private:
    std::array<std::array<char, 8>, 8> board_{}; // [row][col], 0 = empty
    bool whiteToMove_ = true;
    bool castleWK_ = true, castleWQ_ = true, castleBK_ = true, castleBQ_ = true;
    int epR_ = -1, epC_ = -1; // en-passant target square, -1 = none
    int halfmove_ = 0;        // halfmove clock (50-move rule)
    int fullmove_ = 1;        // fullmove number

    void clear();
    void loadPlacement(const std::string &placement);
};

#endif // DRIVER_POSITION_H
