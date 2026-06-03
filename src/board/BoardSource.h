// BoardSource.h
//
// Abstract interface for "something that emits board-position frames."
//
// The whole driver is built around this seam. A BoardSource knows how to
// produce a stream of placement-only FEN strings (one per board state change)
// and hand each one to a registered callback. It knows NOTHING about move
// detection, scid, or what happens downstream.
//
// Two concrete implementations exist:
//   - EasyLinkSource : wraps the real Chessnut SDK (USB/HID hardware).
//   - FakeBoardSource: feeds frames from a test harness (no hardware).
//
// Because both implement the same interface, the rest of the driver (the
// debouncer, move detector, scid bridge) is written once and tested against
// the fake before the real board ever arrives.

#ifndef DRIVER_BOARD_SOURCE_H
#define DRIVER_BOARD_SOURCE_H

#include <functional>
#include <string>

class BoardSource {
  public:
    // A consumer-supplied callback. Receives one placement-only FEN
    // (e.g. "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR") per board state
    // change. The FEN's first field only -- no side-to-move, castling, etc.
    using FrameHandler = std::function<void(const std::string &placementFen)>;

    virtual ~BoardSource() = default;

    // Register the callback invoked for every frame. Replaces any previous
    // handler. Pass an empty std::function to detach. Should be called before
    // start() so no frame is missed.
    virtual void setFrameHandler(FrameHandler handler) = 0;

    // Begin producing frames. For hardware this connects and enters real-time
    // mode. Returns true if the source is live, false on failure (e.g. no
    // board connected). Safe to call once; calling again while running is a
    // no-op that returns the current state.
    virtual bool start() = 0;

    // Stop producing frames and release resources. Safe to call when already
    // stopped. After stop() the handler will not be invoked again until a
    // subsequent successful start().
    virtual void stop() = 0;

    // Whether the source is currently live and may invoke the handler.
    virtual bool isRunning() const = 0;
};

#endif // DRIVER_BOARD_SOURCE_H
