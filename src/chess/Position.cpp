// Position.cpp -- see Position.h for the design rationale.

#include "chess/Position.h"

#include <cctype>
#include <cstdlib>

namespace {
// File/rank helpers. col 0 = 'a', row 0 = rank 8.
char fileChar(int c) { return static_cast<char>('a' + c); }
char rankChar(int r) { return static_cast<char>('8' - r); }

std::string squareName(int r, int c) {
    return std::string{fileChar(c), rankChar(r)};
}
} // namespace

std::string Move::uci() const {
    std::string s = squareName(fromR, fromC) + squareName(toR, toC);
    if (promo != 0) {
        s += promo;
    }
    return s;
}

bool Position::isWhitePiece(char p) {
    return p != 0 && std::isupper(static_cast<unsigned char>(p)) != 0;
}
bool Position::isBlackPiece(char p) {
    return p != 0 && std::islower(static_cast<unsigned char>(p)) != 0;
}

bool Position::isOwnPiece(int r, int c) const {
    char p = board_[r][c];
    return whiteToMove_ ? isWhitePiece(p) : isBlackPiece(p);
}
bool Position::isEnemyPiece(int r, int c) const {
    char p = board_[r][c];
    return whiteToMove_ ? isBlackPiece(p) : isWhitePiece(p);
}

void Position::clear() {
    for (auto &row : board_) {
        row.fill(0);
    }
}

void Position::loadPlacement(const std::string &placement) {
    clear();
    int r = 0, c = 0;
    for (char ch : placement) {
        if (ch == '/') {
            ++r;
            c = 0;
        } else if (std::isdigit(static_cast<unsigned char>(ch))) {
            c += ch - '0';
        } else {
            if (r < 8 && c < 8) {
                board_[r][c] = ch;
            }
            ++c;
        }
    }
}

Position Position::startingPosition() {
    Position p;
    p.loadPlacement("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR");
    p.whiteToMove_ = true;
    p.castleWK_ = p.castleWQ_ = p.castleBK_ = p.castleBQ_ = true;
    p.epR_ = p.epC_ = -1;
    p.halfmove_ = 0;
    p.fullmove_ = 1;
    return p;
}

Position Position::fromPlacement(const std::string &placement, bool whiteToMove) {
    Position p;
    p.loadPlacement(placement);
    p.whiteToMove_ = whiteToMove;
    // Only claim a castling right if king and rook sit on their home squares.
    // (row 7 = rank 1 white, row 0 = rank 8 black; col 4 = e, 0 = a, 7 = h.)
    p.castleWK_ = (p.board_[7][4] == 'K' && p.board_[7][7] == 'R');
    p.castleWQ_ = (p.board_[7][4] == 'K' && p.board_[7][0] == 'R');
    p.castleBK_ = (p.board_[0][4] == 'k' && p.board_[0][7] == 'r');
    p.castleBQ_ = (p.board_[0][4] == 'k' && p.board_[0][0] == 'r');
    p.epR_ = p.epC_ = -1;
    p.halfmove_ = 0;
    p.fullmove_ = 1;
    return p;
}

std::string Position::placement() const {
    std::string out;
    for (int r = 0; r < 8; ++r) {
        int empty = 0;
        for (int c = 0; c < 8; ++c) {
            if (board_[r][c] == 0) {
                ++empty;
            } else {
                if (empty) {
                    out += std::to_string(empty);
                    empty = 0;
                }
                out += board_[r][c];
            }
        }
        if (empty) {
            out += std::to_string(empty);
        }
        if (r != 7) {
            out += '/';
        }
    }
    return out;
}

std::string Position::fullFen() const {
    std::string out = placement();
    out += ' ';
    out += (whiteToMove_ ? 'w' : 'b');
    out += ' ';

    std::string rights;
    if (castleWK_) rights += 'K';
    if (castleWQ_) rights += 'Q';
    if (castleBK_) rights += 'k';
    if (castleBQ_) rights += 'q';
    out += rights.empty() ? "-" : rights;
    out += ' ';

    if (epR_ >= 0) {
        out += squareName(epR_, epC_);
    } else {
        out += '-';
    }
    out += ' ';
    out += std::to_string(halfmove_);
    out += ' ';
    out += std::to_string(fullmove_);
    return out;
}

void Position::applyMove(const Move &m) {
    char piece = board_[m.fromR][m.fromC];
    bool white = isWhitePiece(piece);
    char lower = static_cast<char>(std::tolower(static_cast<unsigned char>(piece)));
    bool isPawn = (lower == 'p');
    bool isKing = (lower == 'k');

    bool targetOccupied = (board_[m.toR][m.toC] != 0);
    bool diagonal = (m.fromC != m.toC);
    bool enPassant = isPawn && diagonal && !targetOccupied;
    bool castle = isKing && std::abs(m.toC - m.fromC) == 2;
    bool capture = targetOccupied || enPassant;

    // Move the piece.
    board_[m.fromR][m.fromC] = 0;
    char placed = piece;
    if (m.promo != 0) {
        placed = white ? static_cast<char>(std::toupper(m.promo))
                       : static_cast<char>(std::tolower(m.promo));
    }
    board_[m.toR][m.toC] = placed;

    // En passant: remove the captured pawn (it sits on the mover's start rank,
    // the destination file).
    if (enPassant) {
        board_[m.fromR][m.toC] = 0;
    }

    // Castling: move the rook too.
    if (castle) {
        if (m.toC == 6) { // king-side: rook h -> f
            board_[m.fromR][5] = board_[m.fromR][7];
            board_[m.fromR][7] = 0;
        } else { // queen-side: rook a -> d
            board_[m.fromR][3] = board_[m.fromR][0];
            board_[m.fromR][0] = 0;
        }
    }

    // --- update castling rights ---
    if (isKing) {
        if (white) { castleWK_ = castleWQ_ = false; }
        else       { castleBK_ = castleBQ_ = false; }
    }
    // Rook leaving a home square.
    auto rookLeft = [&](int r, int c) {
        if (r == 7 && c == 0) castleWQ_ = false;
        if (r == 7 && c == 7) castleWK_ = false;
        if (r == 0 && c == 0) castleBQ_ = false;
        if (r == 0 && c == 7) castleBK_ = false;
    };
    if (lower == 'r') {
        rookLeft(m.fromR, m.fromC);
    }
    // Rook captured on a home square (the destination of a capture).
    if (targetOccupied) {
        rookLeft(m.toR, m.toC); // harmless if the captured piece wasn't a rook
    }

    // --- en-passant target for the NEXT move ---
    if (isPawn && std::abs(m.toR - m.fromR) == 2) {
        epR_ = (m.fromR + m.toR) / 2;
        epC_ = m.fromC;
    } else {
        epR_ = epC_ = -1;
    }

    // --- clocks ---
    if (isPawn || capture) {
        halfmove_ = 0;
    } else {
        ++halfmove_;
    }
    if (!whiteToMove_) {
        ++fullmove_; // a full move completes after Black moves
    }

    whiteToMove_ = !whiteToMove_;
}
