// LedSink.h
//
// Optional capability interface for "a board whose squares can be lit".
//
// WHY THIS IS SEPARATE FROM BoardSource
// -------------------------------------
// BoardSource is about *producing* frames -- every board does that, so it is
// the mandatory interface the whole pipeline is built on. Lighting LEDs is a
// capability only *some* boards have (the Chessnut Go does; a fake test board
// does not; some real boards do not). Forcing LED methods onto BoardSource
// would make every future source implement a feature it might not support.
//
// So LED support is a SECOND, opt-in interface. A board that can light squares
// implements both BoardSource and LedSink:
//
//     class EasyLinkSource : public BoardSource, public LedSink { ... };
//
// Consumers that want to light squares (e.g. LedController) hold a LedSink*,
// not a concrete board type. main obtains it with a single dynamic_cast at
// wiring time:
//
//     LedSink *leds = dynamic_cast<LedSink *>(source.get());
//     // non-null  -> board supports LEDs, wire up feedback
//     // null      -> board has no LEDs (fake board, or a future board
//     //              without them); LED feedback is simply skipped
//
// This keeps LED code free of any concrete-board knowledge: it works with any
// present or future BoardSource that also implements LedSink, and degrades to
// a no-op for those that do not -- exactly the extensibility BoardSource was
// designed for.

#ifndef DRIVER_LED_SINK_H
#define DRIVER_LED_SINK_H

#include <string>
#include <vector>

class LedSink {
  public:
    virtual ~LedSink() = default;

    // Light exactly the given squares (algebraic, e.g. {"e2", "e4"}), turning
    // every other square off. An empty list clears the board. Returns false if
    // the board is not in a state to accept the command (e.g. not running).
    virtual bool setLedSquares(const std::vector<std::string> &squares) = 0;

    // Turn all LEDs off.
    virtual bool clearLeds() = 0;
};

#endif // DRIVER_LED_SINK_H
