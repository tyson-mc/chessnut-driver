// Debouncer.h
//
// Collapses the BURST of transit frames a board emits during a move into the
// single STABLE frame the MoveDetector expects.
//
// THE PROBLEM
// -----------
// One physical move fires several callbacks: lift a piece (a square empties),
// maybe remove a captured piece, place the piece (a square fills). Mid-move
// frames show half-finished, often illegal positions. The detector must only
// ever see the FINAL, settled position -- never the in-transit ones.
//
// THE RULE
// --------
// "Stable" = the placement has stopped changing for a quiet period. Every time
// a new placement arrives we (re)start a timer; if the placement is still the
// same when the timer elapses, we emit it as stable. A placement identical to
// the last one we already emitted is ignored (no spurious re-emit).
//
// TIME IS INJECTED
// ----------------
// The debouncer does not call the clock itself. The caller feeds frames with a
// timestamp (onFrame) and separately drives time forward (tick). This keeps it
// pure and unit-testable with a fake clock -- no sleeping in tests -- and lets
// the real driver use a steady_clock and a small polling loop or timer thread.

#ifndef DRIVER_DEBOUNCER_H
#define DRIVER_DEBOUNCER_H

#include <chrono>
#include <functional>
#include <string>

class Debouncer {
  public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;
    using StableHandler = std::function<void(const std::string &placement)>;

    // quietPeriod: how long a placement must remain unchanged before it is
    // considered stable. ~250-400ms is a good starting point for a board.
    explicit Debouncer(std::chrono::milliseconds quietPeriod);

    void setStableHandler(StableHandler handler) { handler_ = std::move(handler); }

    // Feed a raw placement frame observed at time 'now'.
    void onFrame(const std::string &placement, TimePoint now);

    // Advance time to 'now'; if the pending placement has been quiet long
    // enough, emit it as stable. Call this regularly (e.g. each poll tick) and
    // right after onFrame.
    void tick(TimePoint now);

  private:
    void maybeEmit(TimePoint now);

    std::chrono::milliseconds quiet_;
    StableHandler handler_;

    bool havePending_ = false;     // is there a candidate awaiting settle?
    std::string pending_;          // the candidate placement
    TimePoint pendingSince_;       // when 'pending_' last changed
    std::string lastEmitted_;      // last placement emitted as stable
    bool haveEmitted_ = false;
};

#endif // DRIVER_DEBOUNCER_H
