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
#include "chess/MoveDetector.h"
#include "scid/ScidBridge.h"

#ifdef USE_FAKE_BOARD
#include "board/FakeBoardSource.h"
#include <cstdlib> 
#include <fstream>
#include <sstream>
#include <windows.h>  
#else
#include "board/EasyLinkSource.h"
#endif

#include <atomic>
#include <chrono>
#include <csignal>
#include <memory>
#include <string>
#include <thread>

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

    // Create the board source BEFORE the stable handler, so the handler's
    // [&] capture can see `led`. The real build exposes LED control via the
    // concrete EasyLinkSource; the fake build has no board to light, so `led`
    // stays null and every `if (led)` guard below is simply skipped.
#ifdef USE_FAKE_BOARD
    auto source = std::make_unique<FakeBoardSource>();
    EasyLinkSource *led = nullptr;
#else
    auto source = std::make_unique<EasyLinkSource>();
    EasyLinkSource *led = source.get(); // non-owning; source still owns it
#endif

    // Debounced stable frames -> detector -> scid (+ LED feedback).
    debouncer.setStableHandler([&](const std::string &placement) {
        MoveDetector::Decision d = detector.onStableFrame(placement);
        switch (d.type) {
        case MoveDetector::Type::Move:
            bridge.sendMove(d.uci);
            // Light the from/to squares as a persistent "last move" indicator.
            if (led) led->setLedSquares({d.uci.substr(0, 2), d.uci.substr(2, 2)});
            break;
        case MoveDetector::Type::Takeback:
            for (int i = 0; i < d.count; ++i) {
                bridge.sendTakeback();
            }
            // Clear the highlight; the reversed move is no longer "last".
            if (led) led->clearLeds();
            break;
        case MoveDetector::Type::None:
        case MoveDetector::Type::Unknown:
            break;
        }
        bridge.setCurrentFen(detector.currentFullFen());
    });

    source->setFrameHandler([&](const std::string &placement) {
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
