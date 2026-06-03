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

#include "board/Debouncer.h"
#include "chess/MoveDetector.h"
#include "scid/ScidBridge.h"

#ifdef USE_FAKE_BOARD
#include "board/FakeBoardSource.h"
#include <fstream>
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
} // namespace

int main(int argc, char **argv) {
    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);

    ScidBridge bridge;
    bridge.setInitMessage("Chessnut EasyLink driver ready");
    bridge.setSysInfo("Chessnut EasyLink driver v0.1");

    MoveDetector detector;
    Debouncer debouncer(std::chrono::milliseconds(300));

    // Debounced stable frames -> detector -> scid.
    debouncer.setStableHandler([&](const std::string &placement) {
        MoveDetector::Decision d = detector.onStableFrame(placement);
        switch (d.type) {
        case MoveDetector::Type::Move:
            bridge.sendMove(d.uci);
            break;
        case MoveDetector::Type::Takeback:
            for (int i = 0; i < d.count; ++i) {
                bridge.sendTakeback();
            }
            break;
        case MoveDetector::Type::None:
        case MoveDetector::Type::Unknown:
            break; // nothing to send (Unknown could trigger a resync later)
        }
        // Keep scid's getposition answer current.
        bridge.setCurrentFen(detector.currentFullFen());
    });

#ifdef USE_FAKE_BOARD
    auto source = std::make_unique<FakeBoardSource>();
#else
    auto source = std::make_unique<EasyLinkSource>();
#endif

    // Raw board frames -> debouncer (stamped now).
    source->setFrameHandler([&](const std::string &placement) {
        debouncer.onFrame(placement, Debouncer::Clock::now());
    });

    if (!source->start()) {
        // Could not bring the board up; tell scid nothing and exit non-zero.
        return 1;
    }
    bridge.announceReady();

    // The scid read loop runs on its own thread (it blocks on stdin), while the
    // main thread ticks the debouncer so pending frames can settle even when no
    // new frame arrives.
    std::thread scidThread([&] { bridge.runReadLoop(); });

#ifdef USE_FAKE_BOARD
    // TEST HOOK (fake build only): if a frames-file path is given as the first
    // argument, read placement FENs from it -- one per line, blank lines and
    // lines starting with '#' ignored -- and push them into the fake board with
    // a small delay between frames so the debouncer behaves as it would with a
    // real board. This is separate from stdin (which the scid loop owns).
    std::thread frameThread;
    if (argc > 1) {
        std::string path = argv[1];
        frameThread = std::thread([&, path] {
            std::ifstream in(path);
            std::string line;
            while (in && !g_stop.load()) {
                if (!std::getline(in, line)) {
                    break;
                }
                if (line.empty() || line[0] == '#') {
                    continue;
                }
                source->pushFrame(line);
                std::this_thread::sleep_for(std::chrono::milliseconds(60));
            }
        });
    }
#else
    (void)argc;
    (void)argv;
#endif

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
    // Nudge the read loop to finish if it is still blocked on stdin.
    if (scidThread.joinable()) {
        scidThread.join();
    }
    return 0;
}
