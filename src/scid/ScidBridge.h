// ScidBridge.h
//
// The scid-facing side of the driver: speaks scidCommunity's input-engine
// protocol over stdin/stdout. scidCommunity launches this driver as a child
// process and talks to it like a chess engine (xboard/CECP style), per the
// behaviour proven by the project's fake_board.py harness.
//
// PROTOCOL (mirrors the working Python harness exactly)
// -----------------------------------------------------
// Driver -> scid (stdout), on startup:
//   info string <init message>          // signals the board is ready
//
// scid -> driver (stdin), handled in handleCommand():
//   xboard          -> reply: info Engine mode    : xboard
//   getposition     -> reply: info FEN <current-full-fen>
//   getclock        -> ignored (no reply)
//   sysinfo         -> reply: info string <driver description>
//   enginemove <uci>-> the engine replied <uci> (engine-play mode); the driver
//                      lights the move and expects the player to make it. When
//                      the player completes it, the driver answers
//                      "confirmmove <uci>". scid must NOT re-apply the move on
//                      that reply -- it already applied it when announcing.
//   quit            -> request shutdown
//   <anything else> -> ignored
//
// Driver -> scid (stdout), during play:
//   move <uci>       // a detected move, e.g. "move e2e4"
//   takeback         // the player reversed the last move
//   forward          // advance one move on the mainline
//   confirmmove <uci>// player completed a previously announced enginemove
//
// THREADING NOTE
// --------------
// Reading stdin blocks, and moves arrive asynchronously from the board
// callback thread. So writes to stdout (sendMove/sendTakeback) can race with
// the read loop's replies. All stdout writes funnel through a single mutex-
// guarded emit() so lines never interleave. stdout is flushed per line, since
// scid reads line-by-line and a stuck buffer would stall the GUI.

#ifndef DRIVER_SCID_BRIDGE_H
#define DRIVER_SCID_BRIDGE_H

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

class ScidBridge {
  public:
    ScidBridge();

    // Emit the startup banner scid expects ("info string ..."). Call once
    // after construction, before the read loop.
    void announceReady();

    // Run the blocking stdin read loop. Returns when scid sends "quit" or
    // stdin closes (EOF). Intended to run on the main thread.
    void runReadLoop();

    // --- called from the board/detector side (any thread) ---

    // Send a detected move to scid as "move <uci>".
    void sendMove(const std::string &uci);

    // Send a takeback ("takeback") or forward ("forward") navigation.
    void sendTakeback();
    void sendForward();

    // Positive acknowledgment that the player has physically completed a move
    // scid previously announced via "enginemove <uci>". Emitted as
    // "confirmmove <uci>". scid must NOT re-apply the move on receipt -- it
    // already applied it when it announced it; this only closes the loop so
    // scid knows the board now matches and it is the player's turn again.
    void sendConfirmMove(const std::string &uci);

    // Register a handler invoked when scid sends "enginemove <uci>" -- i.e.
    // "the engine replied <uci>; light it and expect the player to make it."
    // ScidBridge itself knows nothing about LEDs, the detector, or game mode;
    // it just parses the command and forwards the UCI, exactly as the
    // debouncer forwards stable frames. Runs on the READ-LOOP THREAD, so the
    // handler must be safe to call from there (main guards the shared pending
    // state with a mutex).
    using EngineMoveHandler = std::function<void(const std::string &uci)>;
    void setEngineMoveHandler(EngineMoveHandler handler) {
        engineMoveHandler_ = std::move(handler);
    }

    // Register a handler invoked when scid sends "hints <uci> <uci> ...", the
    // set of booked continuations from the current position (mainline first,
    // then variations) for the analysis mainline-guide feature. An empty list
    // ("hints" with no moves) means "no booked moves here" -> clear the hint.
    // Like the engine-move handler, ScidBridge only parses and forwards; the
    // LED meaning lives in main/LedController. Runs on the READ-LOOP THREAD.
    using HintsHandler =
        std::function<void(const std::vector<std::string> &uciMoves)>;
    void setHintsHandler(HintsHandler handler) {
        hintsHandler_ = std::move(handler);
    }

    // Update the position reported in response to "getposition". The detector
    // keeps this current; ScidBridge just echoes it. Must be a FULL fen
    // (placement + side-to-move + castling + ep + counters), because that is
    // what scid's protocol expects -- not the board's placement-only frame.
    void setCurrentFen(const std::string &fullFen);

    // Override the strings used in the startup banner / sysinfo reply.
    void setInitMessage(std::string msg);
    void setSysInfo(std::string info);

    // True once "quit" has been received (or EOF). Lets other subsystems wind
    // down.
    bool shouldQuit() const { return quit_.load(); }

  private:
    // Dispatch a single line received from scid.
    void handleCommand(const std::string &line);

    // The single choke point for every stdout write: locks, prints, flushes.
    void emit(const std::string &line);

    std::mutex outMutex_;          // serialises all stdout writes
    std::mutex fenMutex_;          // guards currentFen_
    std::atomic<bool> quit_{false};

    EngineMoveHandler engineMoveHandler_;  // invoked on "enginemove <uci>"
    HintsHandler hintsHandler_;            // invoked on "hints <uci> ..."

    std::string currentFen_ =
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
    std::string initMessage_ = "Chessnut driver initialised";
    std::string sysInfo_ = "Chessnut EasyLink driver v0.1";
};

#endif // DRIVER_SCID_BRIDGE_H
