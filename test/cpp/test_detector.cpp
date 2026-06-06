// test_detector.cpp
//
// Cross-validates MoveDetector against board_sim.cpp. board_sim was written
// independently to emit the placement frames a real board produces for a given
// move. Here we parse board_sim's output, feed each scenario's STABLE frames
// into the detector, and assert the detector deduces back exactly the move
// board_sim was simulating. Two independent implementations agreeing is strong
// evidence both are correct.
//
// It also directly unit-tests Position (FEN round-trips, full-FEN fields) and
// the takeback logic.

#include "chess/MoveDetector.h"
#include "chess/Position.h"

#include <cstdio>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

static int g_pass = 0, g_fail = 0;

static void check(bool cond, const std::string &what) {
    if (cond) {
        ++g_pass;
    } else {
        ++g_fail;
        std::printf("  FAIL: %s\n", what.c_str());
    }
}

// --- Position unit tests ---------------------------------------------------

static void testPositionBasics() {
    std::printf("[Position] basics\n");
    Position p = Position::startingPosition();
    check(p.placement() == "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR",
          "start placement");
    check(p.fullFen() ==
              "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
          "start full fen");

    // 1. e4 -> ep target e3, black to move.
    Move e4{6, 4, 4, 4, 0};
    p.applyMove(e4);
    check(p.fullFen() ==
              "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1",
          "after 1.e4 full fen (ep + side + clocks)");

    // 1... c5 -> ep target c6, white to move, fullmove 2.
    Move c5{1, 2, 3, 2, 0};
    p.applyMove(c5);
    check(p.fullFen() ==
              "rnbqkbnr/pp1ppppp/8/2p5/4P3/8/PPPP1PPP/RNBQKBNR w KQkq c6 0 2",
          "after 1...c5 full fen");
}

static void testCastlingRights() {
    std::printf("[Position] castling rights\n");
    Position p = Position::startingPosition();
    // Move the white king-side rook h1-h2 would need an open square; instead
    // just verify a king move clears both white rights.
    // Play a few moves to free the king, then move it.
    p.applyMove({6, 4, 4, 4, 0}); // e4
    p.applyMove({1, 4, 3, 4, 0}); // e5
    p.applyMove({7, 4, 6, 4, 0}); // Ke2 (illegal in real chess but fine for
                                  // rights bookkeeping)
    std::string fen = p.fullFen();
    check(fen.find(" b ") != std::string::npos, "black to move after Ke2");
    // White lost both castling rights; only kq should remain.
    check(fen.find("kq ") != std::string::npos, "white rights cleared by Ke2");
    check(fen.find("KQkq") == std::string::npos, "no full rights after Ke2");
}

// --- board_sim cross-validation -------------------------------------------

struct Step {
    std::string kind;    // "MOVE" or "TAKEBACK"
    std::string uci;     // for MOVE
    std::string stable;  // the final (stable) placement for this step
};

struct Scenario {
    std::string name;
    std::string baseline;
    std::vector<Step> steps;
};

// Parse the board_sim output format into scenarios.
static std::vector<Scenario> parseSim(const std::string &text) {
    std::vector<Scenario> scenarios;
    std::istringstream in(text);
    std::string line;
    Scenario cur;
    Step step;
    bool inStep = false;

    auto flushStep = [&]() {
        if (inStep) {
            cur.steps.push_back(step);
            inStep = false;
            step = Step{};
        }
    };

    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string tok;
        ls >> tok;
        if (tok == "SCENARIO") {
            flushStep();
            if (!cur.name.empty()) {
                scenarios.push_back(cur);
            }
            cur = Scenario{};
            ls >> cur.name;
        } else if (tok == "BASELINE") {
            ls >> cur.baseline;
        } else if (tok == "MOVE") {
            flushStep();
            step.kind = "MOVE";
            ls >> step.uci;
            inStep = true;
        } else if (tok == "TAKEBACK") {
            flushStep();
            step.kind = "TAKEBACK";
            inStep = true;
        } else if (tok == "FRAME") {
            std::string flag, fen;
            ls >> flag >> fen;
            if (flag == "S") {
                step.stable = fen; // keep the stable frame for this step
            }
        } else if (tok == "END") {
            flushStep();
        }
    }
    flushStep();
    if (!cur.name.empty()) {
        scenarios.push_back(cur);
    }
    return scenarios;
}

// Some scenarios start from a custom placement; seed the detector accordingly.
// board_sim's custom-baseline scenarios are all "white to move" setups.
static void runScenario(const Scenario &sc) {
    std::printf("[sim] %s\n", sc.name.c_str());
    MoveDetector det;
    if (sc.baseline == "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR") {
        det.reset();
    } else {
        det.resetFrom(sc.baseline, /*whiteToMove=*/true);
    }

    for (const auto &st : sc.steps) {
        MoveDetector::Decision d = det.onStableFrame(st.stable);
        if (st.kind == "MOVE") {
            bool ok = (d.type == MoveDetector::Type::Move && d.uci == st.uci);
            check(ok, sc.name + ": expected move " + st.uci + " got " +
                          (d.type == MoveDetector::Type::Move ? d.uci
                                                              : "<non-move>"));
            det.commit(d); // onStableFrame is now pure; advance so the next
                           // step diffs against this move's result.
        } else if (st.kind == "TAKEBACK") {
            check(d.type == MoveDetector::Type::Takeback,
                  sc.name + ": expected takeback");
            det.commit(d); // unwind the history (previously a side effect of
                           // onStableFrame).
        }
    }
}

int main(int argc, char **argv) {
    testPositionBasics();
    testCastlingRights();

    // Read board_sim output from stdin (piped in by the test runner).
    std::string text((std::istreambuf_iterator<char>(std::cin)),
                     std::istreambuf_iterator<char>());
    (void)argc;
    (void)argv;

    auto scenarios = parseSim(text);
    std::printf("Parsed %zu scenarios from board_sim\n", scenarios.size());
    for (const auto &sc : scenarios) {
        runScenario(sc);
    }

    std::printf("\n==== %d passed, %d failed ====\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
