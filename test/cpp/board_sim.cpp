// board_sim.cpp
//
// Test-sequence generator for a Chessnut-style digital chess board driver.
//
// WHY THIS EXISTS
// ---------------
// Your driver receives FEN snapshots from the board via the EasyLink SDK
// real-time callback, diffs consecutive snapshots to deduce moves, and emits
// move/takeback to scid. This program stands in for the *physical board*: it
// produces the exact stream of FEN frames a real board would emit, so you can
// test the driver before hardware arrives.
//
// TWO THINGS THAT MIRROR REAL HARDWARE
// ------------------------------------
// 1. PLACEMENT-ONLY FEN. The board reports piece positions only -- the first
//    field of a FEN (e.g. "rnbqkbnr/pppppppp/8/8/...") -- with no side-to-move,
//    castling rights, en-passant target, or move counters. A sensor grid cannot
//    know those. This matches the game-file format in the SDK docs. Your driver
//    must infer everything else from position diffs.
//
// 2. MULTI-FRAME MOVES. One logical move fires several callbacks as pieces are
//    physically lifted and placed. A quiet move = 2 frames (lift, place). A
//    capture = 3 (remove captured piece, lift mover, place mover). Castling = 4.
//    The intermediate "transit" frames are the jitter your debouncer must
//    swallow; only the final "stable" frame should trigger a move/takeback.
//
// OUTPUT FORMAT (line-based, trivial to parse in a Python harness)
// ----------------------------------------------------------------
//   SCENARIO <name>
//   BASELINE <placement-fen>         # starting position; set driver's baseline
//   MOVE <uci>                       # the move being simulated
//     FRAME T <placement-fen>        # T = transit (should be debounced away)
//     FRAME S <placement-fen>        # S = stable  (driver should act on this)
//   TAKEBACK                         # expect driver to emit a takeback
//     FRAME T <placement-fen>
//     FRAME S <placement-fen>
//   END
//
// The MOVE line carries the UCI your driver is expected to emit on the
// following stable frame. TAKEBACK lines expect a "takeback" emission.
//
// Build:  g++ -std=c++17 -O2 -o board_sim board_sim.cpp     (clang++ identical)
// Run:    ./board_sim            -> all scenarios to stdout
//         ./board_sim > seq.txt  -> capture for the harness

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

// A frame: stable flag + placement-only FEN.
using Frame = std::pair<bool, std::string>;
using Frames = std::vector<Frame>;

class BoardSim {
  public:
    BoardSim() { reset(); }

    // Reset to the standard chess starting position.
    void reset() { setPlacement("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR"); }

    // Load an arbitrary position from a placement-field FEN.
    void setPlacement(const std::string &placement) {
        for (auto &row : b_)
            for (auto &c : row)
                c = 0;
        int r = 0, f = 0;
        for (char ch : placement) {
            if (ch == '/') {
                ++r;
                f = 0;
            } else if (std::isdigit(static_cast<unsigned char>(ch))) {
                f += ch - '0';
            } else {
                if (r < 8 && f < 8)
                    b_[r][f] = ch;
                ++f;
            }
        }
        history_.clear();
    }

    // Current position as a placement-only FEN (what the board would report).
    std::string fen() const {
        std::string out;
        for (int r = 0; r < 8; ++r) {
            int empty = 0;
            for (int f = 0; f < 8; ++f) {
                if (b_[r][f] == 0) {
                    ++empty;
                } else {
                    if (empty) {
                        out += std::to_string(empty);
                        empty = 0;
                    }
                    out += b_[r][f];
                }
            }
            if (empty)
                out += std::to_string(empty);
            if (r != 7)
                out += '/';
        }
        return out;
    }

    // Apply a UCI move ("e2e4", "e7e8q") and return the frames the board would
    // emit. Detects captures, en passant, castling, and promotion from the
    // current board state.
    Frames applyMove(const std::string &uci) {
        int fr, fc, tr, tc;
        sqToRC(uci.substr(0, 2), fr, fc);
        sqToRC(uci.substr(2, 2), tr, tc);
        char promo = uci.size() > 4 ? uci[4] : 0;

        char piece = b_[fr][fc];
        bool white = std::isupper(static_cast<unsigned char>(piece));
        bool isPawn = std::tolower(static_cast<unsigned char>(piece)) == 'p';
        bool isKing = std::tolower(static_cast<unsigned char>(piece)) == 'k';
        bool diagonal = fc != tc;
        bool targetEmpty = b_[tr][tc] == 0;
        bool enPassant = isPawn && diagonal && targetEmpty;
        bool castle = isKing && std::abs(tc - fc) == 2;

        Undo u;
        u.fr = fr; u.fc = fc; u.tr = tr; u.tc = tc;
        u.movedPiece = piece;
        u.promo = (promo != 0);
        u.castle = castle;
        u.capturedPiece = 0;

        Frames frames;

        // 1. Remove a captured piece (its square empties first).
        if (enPassant) {
            u.capRow = fr;  // captured pawn sits beside the mover...
            u.capCol = tc;  // ...on the mover's rank, the target file.
            u.capturedPiece = b_[u.capRow][u.capCol];
            b_[u.capRow][u.capCol] = 0;
            frames.emplace_back(false, fen());
        } else if (!targetEmpty) {
            u.capRow = tr;
            u.capCol = tc;
            u.capturedPiece = b_[tr][tc];
            b_[tr][tc] = 0;
            frames.emplace_back(false, fen());
        }

        // 2. Lift the moving piece.
        b_[fr][fc] = 0;
        frames.emplace_back(false, fen());

        // 3. Castling: lift the rook too.
        if (castle) {
            if (tc == 6) { u.rookFc = 7; u.rookTc = 5; }  // king-side: h->f
            else         { u.rookFc = 0; u.rookTc = 3; }  // queen-side: a->d
            u.rookFr = u.rookTr = fr;
            b_[u.rookFr][u.rookFc] = 0;
            frames.emplace_back(false, fen());
        }

        // 4. Place the moving piece (promotion swaps in the new piece type).
        char placed = piece;
        if (promo)
            placed = white ? std::toupper(promo) : std::tolower(promo);
        b_[tr][tc] = placed;
        frames.emplace_back(false, fen());

        // 5. Castling: place the rook.
        if (castle) {
            b_[u.rookTr][u.rookTc] = (white ? 'R' : 'r');
            frames.emplace_back(false, fen());
        }

        history_.push_back(u);
        markLastStable(frames);
        return frames;
    }

    // Physically reverse the last move (what a player does on a takeback).
    Frames takeback() {
        Frames frames;
        if (history_.empty())
            return frames;
        Undo u = history_.back();
        history_.pop_back();

        bool white = std::isupper(static_cast<unsigned char>(u.movedPiece));

        // Lift whatever now sits on the destination (promoted piece included).
        b_[u.tr][u.tc] = 0;
        frames.emplace_back(false, fen());

        // Castling: lift the rook back off its post-castle square.
        if (u.castle) {
            b_[u.rookTr][u.rookTc] = 0;
            frames.emplace_back(false, fen());
        }

        // Restore the moved piece on its origin (a promo reverts to a pawn).
        b_[u.fr][u.fc] = u.movedPiece;
        frames.emplace_back(false, fen());

        // Castling: put the rook back.
        if (u.castle) {
            b_[u.rookFr][u.rookFc] = (white ? 'R' : 'r');
            frames.emplace_back(false, fen());
        }

        // Restore any captured piece on its original square.
        if (u.capturedPiece) {
            b_[u.capRow][u.capCol] = u.capturedPiece;
            frames.emplace_back(false, fen());
        }

        markLastStable(frames);
        return frames;
    }

  private:
    struct Undo {
        int fr, fc, tr, tc;
        char movedPiece;
        char capturedPiece;
        int capRow = 0, capCol = 0;
        bool castle = false;
        int rookFr = 0, rookFc = 0, rookTr = 0, rookTc = 0;
        bool promo = false;
    };

    char b_[8][8];
    std::vector<Undo> history_;

    // "e4" -> row/col, where row 0 is rank 8 and col 0 is file a.
    static void sqToRC(const std::string &sq, int &r, int &c) {
        c = sq[0] - 'a';
        r = 8 - (sq[1] - '0');
    }

    static void markLastStable(Frames &frames) {
        if (!frames.empty())
            frames.back().first = true;
    }
};

// ---- Printing -------------------------------------------------------------

static void printFrames(const Frames &frames) {
    for (const auto &fr : frames)
        std::printf("  FRAME %c %s\n", fr.first ? 'S' : 'T', fr.second.c_str());
}

static void printMove(BoardSim &sim, const std::string &uci) {
    std::printf("MOVE %s\n", uci.c_str());
    printFrames(sim.applyMove(uci));
}

static void printTakeback(BoardSim &sim) {
    std::printf("TAKEBACK\n");
    printFrames(sim.takeback());
}

static void scenarioHeader(BoardSim &sim, const std::string &name) {
    std::printf("SCENARIO %s\n", name.c_str());
    std::printf("BASELINE %s\n", sim.fen().c_str());
}

// ---- Scenarios ------------------------------------------------------------

static void scOpening(BoardSim &sim) {
    sim.reset();
    scenarioHeader(sim, "opening_giuoco");
    printMove(sim, "e2e4");
    printMove(sim, "e7e5");
    printMove(sim, "g1f3");
    printMove(sim, "b8c6");
    printMove(sim, "f1c4");
    printMove(sim, "f8c5");
    std::printf("END\n\n");
}

static void scCapture(BoardSim &sim) {
    sim.reset();
    scenarioHeader(sim, "capture_exd5");
    printMove(sim, "e2e4");
    printMove(sim, "d7d5");
    printMove(sim, "e4d5");  // pawn takes pawn: remove, lift, place
    std::printf("END\n\n");
}

static void scCastleKingside(BoardSim &sim) {
    sim.reset();
    scenarioHeader(sim, "castle_kingside");
    printMove(sim, "e2e4");
    printMove(sim, "e7e5");
    printMove(sim, "g1f3");
    printMove(sim, "b8c6");
    printMove(sim, "f1c4");
    printMove(sim, "f8c5");
    printMove(sim, "e1g1");  // O-O: king + rook, four transitions
    std::printf("END\n\n");
}

static void scCastleQueenside(BoardSim &sim) {
    // Custom position with the queenside cleared for both sides.
    sim.setPlacement("r3kbnr/pppqpppp/2np4/8/8/2NPB3/PPPQPPPP/R3KBNR");
    scenarioHeader(sim, "castle_queenside");
    printMove(sim, "e1c1");  // white O-O-O
    printMove(sim, "e8c8");  // black O-O-O
    std::printf("END\n\n");
}

static void scEnPassant(BoardSim &sim) {
    sim.reset();
    scenarioHeader(sim, "en_passant");
    printMove(sim, "e2e4");
    printMove(sim, "a7a6");
    printMove(sim, "e4e5");
    printMove(sim, "d7d5");  // black pawn lands beside the white e5 pawn
    printMove(sim, "e5d6");  // en passant: captured pawn is on d5, not d6
    std::printf("END\n\n");
}

static void scPromotion(BoardSim &sim) {
    // White pawn one step from promotion, kings out of the way.
    sim.setPlacement("8/P6k/8/8/8/8/7K/8");
    scenarioHeader(sim, "promotion_queen");
    printMove(sim, "a7a8q");  // lift pawn, place a queen
    std::printf("END\n\n");
}

static void scPromotionCapture(BoardSim &sim) {
    // White pawn on b7 captures a rook on a8 and promotes.
    sim.setPlacement("r6k/1P6/8/8/8/8/7K/8");
    scenarioHeader(sim, "promotion_capture");
    printMove(sim, "b7a8q");  // remove rook, lift pawn, place queen
    std::printf("END\n\n");
}

static void scTakebackQuiet(BoardSim &sim) {
    sim.reset();
    scenarioHeader(sim, "takeback_quiet");
    printMove(sim, "e2e4");
    printTakeback(sim);  // pawn comes back to e2
    std::printf("END\n\n");
}

static void scTakebackCapture(BoardSim &sim) {
    sim.reset();
    scenarioHeader(sim, "takeback_capture");
    printMove(sim, "e2e4");
    printMove(sim, "d7d5");
    printMove(sim, "e4d5");  // capture
    printTakeback(sim);      // white pawn back to e4, black pawn back to d5
    std::printf("END\n\n");
}

static void scTakebackCastle(BoardSim &sim) {
    sim.reset();
    scenarioHeader(sim, "takeback_castle");
    printMove(sim, "e2e4");
    printMove(sim, "e7e5");
    printMove(sim, "g1f3");
    printMove(sim, "b8c6");
    printMove(sim, "f1c4");
    printMove(sim, "f8c5");
    printMove(sim, "e1g1");  // castle
    printTakeback(sim);      // king + rook return
    std::printf("END\n\n");
}

// Sensor noise / human hesitation: a player touches the g1 knight, puts it
// back, there is a brief sensor flicker, and only then plays e4. The driver
// must debounce all of this and emit a single move e2e4.
static void scJitter(BoardSim &sim) {
    sim.reset();
    scenarioHeader(sim, "jitter_hesitation");
    std::printf("MOVE e2e4\n");
    const char *start = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR";
    // touched the knight (g1 lifted)...
    std::printf("  FRAME T rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKB1R\n");
    // ...put it back.
    std::printf("  FRAME T %s\n", start);
    // sensor flicker on e2 (briefly misreads as empty, then back).
    std::printf("  FRAME T rnbqkbnr/pppppppp/8/8/8/8/PPPP1PPP/RNBQKBNR\n");
    std::printf("  FRAME T %s\n", start);
    // the actual move: lift e2, place e4.
    std::printf("  FRAME T rnbqkbnr/pppppppp/8/8/8/8/PPPP1PPP/RNBQKBNR\n");
    std::printf("  FRAME S rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR\n");
    sim.applyMove("e2e4");  // keep sim state consistent if extended later
    std::printf("END\n\n");
}

int main(int argc, char **argv) {
    BoardSim sim;

    // Optional: run a single scenario by name, else run all.
    std::string only = (argc > 1) ? argv[1] : "";

    struct Entry {
        const char *name;
        void (*fn)(BoardSim &);
    };
    const Entry table[] = {
        {"opening_giuoco", scOpening},
        {"capture_exd5", scCapture},
        {"castle_kingside", scCastleKingside},
        {"castle_queenside", scCastleQueenside},
        {"en_passant", scEnPassant},
        {"promotion_queen", scPromotion},
        {"promotion_capture", scPromotionCapture},
        {"takeback_quiet", scTakebackQuiet},
        {"takeback_capture", scTakebackCapture},
        {"takeback_castle", scTakebackCastle},
        {"jitter_hesitation", scJitter},
    };

    for (const auto &e : table) {
        if (only.empty() || only == e.name)
            e.fn(sim);
    }
    return 0;
}
