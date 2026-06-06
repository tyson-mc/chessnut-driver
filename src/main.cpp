// main.cpp
//
// Entry point: constructs the pipeline and runs it.
//
//   BoardSource --(raw FEN)--> Debouncer --(stable FEN)--> MoveDetector
//        --(move/takeback)--> ScidBridge --(stdout)--> scidCommunity
//
// All the logic lives in the testable classes; main just wires them and owns
// the run loop. Build with -DUSE_FAKE_BOARD to swap in FakeBoardSource for a
// hardware-free smoke test driven from stdin.
//
// FRAME INJECTION (fake build only)
// ----------------------------------
// Supply the path to a frames script file via either:
//   1. The Engine parameter field in scidCommunity's input engine dialog
//      (lands in argv[1]) -- simplest, no shell setup needed.
//   2. The environment variable SQIDBERT_FRAMES -- useful when running the
//      driver directly from a shell outside of scid.
//
// argv[1] takes priority. If both are set, argv[1] wins.
//
// FRAMES SCRIPT FORMAT
// --------------------
// One directive per line. Leading/trailing whitespace is stripped.
// Blank lines and lines starting with '#' are ignored.
//
//   <placement-FEN>
//       Push one raw board frame into the fake source. The FEN must be the
//       placement-only field (no side/castling/ep/clocks). This is what the
//       real board sends, and what EasyLinkSource passes to the debouncer.
//       Example:
//           rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR
//
//   delay <ms>
//       Override the inter-frame delay used for subsequent frames.
//       Default is 60 ms (fast enough to look like board traffic; the
//       debouncer's 300 ms quiet window is what throttles detection).
//       Example:
//           delay 120
//
//   wait <ms>
//       Pause the frame thread for the given number of milliseconds without
//       pushing any frames. Useful to give scid time to process a move before
//       the script advances, or to simulate a player thinking.
//       Example:
//           wait 500
//
// HOW A MOVE LOOKS IN THE SCRIPT
// --------------------------------
// The real board emits several frames per move: typically 1-3 "transit" frames
// (lifted piece, half-placed piece) before the settled frame. You can reproduce
// that exactly, or just push the final frame once -- the debouncer will still
// emit it as stable after its quiet window.
//
// Minimal (one final frame per move -- recommended for scripted games):
//   # e2e4
//   rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR
//
// Realistic (transit frames + final, matches real board traffic):
//   # e2e4 -- lift e2
//   rnbqkbnr/pppppppp/8/8/8/8/PPPP1PPP/RNBQKBNR
//   # e2e4 -- place e4
//   rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR
//
// After the last frame in the file the frame thread waits for the debouncer
// to settle (one full quiet period) and then sets g_stop, which tears down
// the driver cleanly. This means scid sees all moves before the process exits.

#include "board/Debouncer.h"
#include "board/LedController.h"
#include "board/LedSink.h"
#include "chess/HintLeds.h"
#include "chess/MoveDetector.h"
#include "scid/ScidBridge.h"

#ifdef USE_FAKE_BOARD
#include "board/FakeBoardSource.h"
#include <cstdlib>   // std::getenv
#include <fstream>
#include <sstream>
#include <windows.h>   // add near the top with the other includes
#else
#include "board/EasyLinkSource.h"
#endif

#include <atomic>
#include <chrono>
#include <csignal>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace {
std::atomic<bool> g_stop{false};
void onSignal(int) { g_stop.store(true); }

#ifdef USE_FAKE_BOARD
// Trim leading/trailing ASCII whitespace from a line read from the script.
std::string trimLine(const std::string &s) {
    const char *ws = " \t\r\n\f\v";
    const auto first = s.find_first_not_of(ws);
    if (first == std::string::npos) return "";
    const auto last  = s.find_last_not_of(ws);
    return s.substr(first, last - first + 1);
}
#endif
} // namespace

int main(int argc, char **argv) {
    std::signal(SIGINT,  onSignal);
    std::signal(SIGTERM, onSignal);

    ScidBridge bridge;
#ifdef USE_FAKE_BOARD
    bridge.setInitMessage("Chessboard found and initialised [FAKE BOARD]");
#else
    bridge.setInitMessage("Chessboard found and initialised");
#endif
    bridge.setSysInfo("Chessnut EasyLink driver v0.1");

    MoveDetector detector;
    Debouncer debouncer(std::chrono::milliseconds(300));

    // Create the board source BEFORE the handlers so their [&] captures can see
    // `ledCtrl`.
#ifdef USE_FAKE_BOARD
    auto source = std::make_unique<FakeBoardSource>();
#else
    auto source = std::make_unique<EasyLinkSource>();
#endif

    // Ask the board, through the optional LedSink capability interface, whether
    // it can light squares. A board that supports LEDs (EasyLinkSource) yields
    // a non-null sink; one that does not (FakeBoardSource) yields null. The
    // controller takes the sink either way and no-ops when it is null, so the
    // same wiring works for every board -- no concrete-type knowledge here.
    LedSink *ledSink = dynamic_cast<LedSink *>(source.get());

    // Live LED feedback: lights every square that differs from the committed
    // position. Driven by RAW frames (instant lift/place feedback); the
    // committed reference advances whenever the detector accepts a move or
    // takeback. Null sink => no-op.
    LedController ledCtrl(ledSink);
    ledCtrl.setCommittedPlacement(detector.currentPlacement()); // start position

    // ENGINE-PLAY GATE STATE
    // ----------------------
    // When scid is running an engine game it announces the engine's reply via
    // "enginemove <uci>". While such a move is pending, the only valid board
    // input is that exact move: the board holds the target lit (reject) until
    // the player makes it, then we answer "confirmmove" (scid must NOT
    // re-apply). Outside this window the driver behaves exactly as before
    // (analysis / the player's own turn): every detected move is emitted.
    //
    // THREADING: enginemove arrives on the scid READ-LOOP thread; the stable
    // handler runs on the FRAME thread. The pending slot is shared, so a mutex
    // guards it -- the same discipline ScidBridge uses for currentFen_.
    std::mutex pendingMutex;
    std::optional<std::string> pendingEngineMove;

    // scid -> driver: "enginemove <uci>". Arm the gate and light the move's
    // from/to as the overlay target. (Read-loop thread.)
    bridge.setEngineMoveHandler([&](const std::string &uci) {
        {
            std::lock_guard<std::mutex> lk(pendingMutex);
            pendingEngineMove = uci;
        }
        if (uci.size() >= 4) {
            const std::string from = uci.substr(0, 2);
            const std::string to   = uci.substr(2, 2);
            ledCtrl.setTargetSquares({from, to});
        }
    });

    // ANALYSIS MAINLINE-GUIDE STATE
    // -----------------------------
    // scid pushes "hints <uci> ..." (booked continuations from the current
    // position, mainline first) on every position change while in analysis.
    // The hint set is shared: written on the read-loop thread, read in the LED
    // path (frame thread), so a mutex guards it.
    std::mutex hintsMutex;
    std::vector<std::string> hintMoves;

    bridge.setHintsHandler([&](const std::vector<std::string> &moves) {
        {
            std::lock_guard<std::mutex> lk(hintsMutex);
            hintMoves = moves;
        }
        // Force the LEDs to re-render at the new position even if no raw frame
        // arrives immediately: feed the current committed placement back in so
        // the resting-state hint (mainline next move) lights right away.
        ledCtrl.onRawFrame(detector.currentPlacement());
    });

    // Hint provider: per raw frame, translate (committed, raw, side, hints)
    // into the squares to light, or decline (-> plain diff). Pure logic lives
    // in chess/HintLeds; this lambda just supplies the live committed position,
    // side to move, and the current hint set under the lock.
    ledCtrl.setHintProvider(
        [&](const std::string &raw) -> LedController::HintLeds {
            std::vector<std::string> moves;
            {
                std::lock_guard<std::mutex> lk(hintsMutex);
                moves = hintMoves;
            }
            LedController::HintLeds out;
            if (moves.empty()) {
                return out; // no hint -> plain diff
            }
            HintResult r = computeHintLeds(detector.currentPlacement(), raw,
                                           detector.whiteToMove(), moves);
            out.hint = r.hint;
            out.squares = r.squares;
            return out;
        });

    // Debounced stable frames -> detector -> scid. On a committed move or
    // takeback the detector's position advances, so we re-point the LED
    // controller's reference at it: the board now matches, the diff goes empty,
    // and the highlight clears. An Unknown (illegal/incomplete) move does NOT
    // advance the reference, so its squares stay lit.
    debouncer.setStableHandler([&](const std::string &placement) {
        MoveDetector::Decision d = detector.onStableFrame(placement);

        // Snapshot whether we are waiting on an announced engine move.
        std::optional<std::string> expecting;
        {
            std::lock_guard<std::mutex> lk(pendingMutex);
            expecting = pendingEngineMove;
        }

        if (expecting) {
            // ENGINE PLAY, opponent's move pending: only the announced move is
            // a valid input. Anything else is REJECTED -- do not commit, do not
            // confirm, leave the target lit so the board keeps indicating it.
            if (d.type == MoveDetector::Type::Move && d.uci == *expecting) {
                detector.commit(d);                 // advance to the engine move
                bridge.sendConfirmMove(d.uci);      // positive ack (no re-apply)
                ledCtrl.clearTarget();              // resume the diff rule
                ledCtrl.setCommittedPlacement(detector.currentPlacement());
                bridge.setCurrentFen(detector.currentFullFen());
                std::lock_guard<std::mutex> lk(pendingMutex);
                pendingEngineMove.reset();
            }
            // else: reject. onStableFrame is pure, so the detector did NOT
            // advance on the wrong move -- the next attempt re-deduces against
            // the same committed position. Nothing to roll back.
            return;
        }

        // NORMAL PATH (analysis / the player's own turn): accept and commit
        // immediately, reproducing the previous deduce-and-commit-in-one
        // semantics.
        switch (d.type) {
        case MoveDetector::Type::Move:
            detector.commit(d);
            bridge.sendMove(d.uci);
            ledCtrl.setCommittedPlacement(detector.currentPlacement());
            break;
        case MoveDetector::Type::Takeback:
            detector.commit(d);
            for (int i = 0; i < d.count; ++i) {
                bridge.sendTakeback();
            }
            ledCtrl.setCommittedPlacement(detector.currentPlacement());
            break;
        case MoveDetector::Type::None:
        case MoveDetector::Type::Unknown:
            break;
        }
        bridge.setCurrentFen(detector.currentFullFen());
    });

    // Raw frames feed BOTH the debouncer (move detection) and the LED
    // controller (live lighting). The controller sees every frame unfiltered,
    // so the lift/place lighting reacts instantly.
    source->setFrameHandler([&](const std::string &placement) {
        ledCtrl.onRawFrame(placement);
        debouncer.onFrame(placement, Debouncer::Clock::now());
    });

    if (!source->start()) {
        return 1;
    }
    bridge.announceReady();

    std::thread scidThread([&] { bridge.runReadLoop(); });

#ifdef USE_FAKE_BOARD
    // -----------------------------------------------------------------------
    // FRAME INJECTION THREAD (fake build only)
    //
    // Resolve the frames script path: argv[1] wins (set via scid's Engine
    // parameter field), falling back to the SQIDBERT_FRAMES env var for
    // shell invocations outside of scid.
    // -----------------------------------------------------------------------
    std::thread frameThread;

    std::string framesPath;
    if (argc > 1 && argv[1] != nullptr && argv[1][0] != '\0') {
        framesPath = argv[1];
    } else {
        const char *framesEnv = std::getenv("SQIDBERT_FRAMES");
        if (framesEnv != nullptr && framesEnv[0] != '\0') {
            framesPath = framesEnv;
        }
    }

    if (!framesPath.empty()) {
        frameThread = std::thread([&, framesPath] {
            std::ifstream in(framesPath);
            if (!in) {
                // Can't open the file; driver sits idle but scid still works.
                return;
            }

            #ifdef USE_FAKE_BOARD
            {
              std::ofstream dbg("C:/Users/myfri/debug.txt");
              dbg << "argc=" << argc << "\n";
              for (int i = 0; i < argc; ++i) {
                dbg << "argv[" << i << "]=[" << argv[i] << "]\n";
              }
              dbg << "framesPath=[" << framesPath << "]\n";
            }
            #endif

            // Inter-frame delay; overridable per-script with "delay <ms>".
            std::chrono::milliseconds frameDelay{60};

            std::string line;
            while (std::getline(in, line) && !g_stop.load()) {
                line = trimLine(line);

                if (line.empty() || line[0] == '#') {
                    continue;
                }

                // --- delay <ms> ---
                if (line.rfind("delay ", 0) == 0) {
                    std::istringstream ss(line.substr(6));
                    long ms = 60;
                    ss >> ms;
                    if (ms >= 0) {
                        frameDelay = std::chrono::milliseconds(ms);
                    }
                    continue;
                }

                // --- wait <ms> ---
                if (line.rfind("wait ", 0) == 0) {
                    std::istringstream ss(line.substr(5));
                    long ms = 0;
                    ss >> ms;
                    if (ms > 0) {
                        std::this_thread::sleep_for(
                            std::chrono::milliseconds(ms));
                    }
                    continue;
                }

                // --- placement FEN ---
                source->pushFrame(line);
                std::this_thread::sleep_for(frameDelay);
            }

            // Wait one full debouncer quiet period so the last frame settles
            // before we signal shutdown.
            if (!g_stop.load()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(400));
            }

            g_stop.store(true);
        });
    }
#else
    (void)argc;
    (void)argv;
#endif // USE_FAKE_BOARD

    while (!g_stop.load() && !bridge.shouldQuit()) {
        debouncer.tick(Debouncer::Clock::now());
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }

    source->stop();

#ifdef USE_FAKE_BOARD
    if (frameThread.joinable()) {
        frameThread.join();
    }
#endif

    if (scidThread.joinable()) {
        scidThread.join();
    }
    return 0;
}
