// EasyLinkSource.h
//
// Concrete BoardSource backed by the Chessnut EasyLink SDK (real hardware).
//
// Responsibilities:
//   - Drive the SDK init sequence: connect -> register callback -> real-time.
//   - Translate the SDK's C callback (a bare function pointer that cannot
//     capture state) into a call on this object's FrameHandler.
//   - Clean teardown on stop()/destruction.
//
// THE CALLBACK TRAMPOLINE
// -----------------------
// The SDK callback type is `void(ABI*)(const char*, size_t)` -- a plain C
// function pointer. It cannot be a capturing lambda or a bound member, so it
// cannot carry a `this`. The standard workaround is a static "trampoline"
// function plus a single instance pointer: the SDK calls the static function,
// which forwards to the live instance. The trampoline MUST carry the SDK's
// `ABI` calling convention so its type matches cl_realtimeCallback exactly
// (matters for __cdecl on 32-bit Windows). Because a machine has exactly one
// board connected through one SDK, a single instance pointer is sufficient and
// is the pattern the SDK's own example uses.
//
// This implies EasyLinkSource is effectively a singleton at runtime: creating
// two simultaneously is unsupported (the second would steal the trampoline).
// That matches reality -- there is one SDK, one board.

#ifndef DRIVER_EASYLINK_SOURCE_H
#define DRIVER_EASYLINK_SOURCE_H

#include "board/BoardSource.h"

#include <cstddef>
#include <string>
#include <vector>

// Brings in the EXTERN_FLAGS / ABI macros and the SDK signatures. Included in
// the header (not just the .cpp) because the trampoline declaration below needs
// the ABI calling-convention macro. The SDK header already wraps itself in
// extern "C" via its #ifdef __cplusplus guard.
#include "easy_link_c.h"

struct EasyLinkSourceTest;  

class EasyLinkSource : public BoardSource {
  friend struct EasyLinkSourceTest;
  public:
    EasyLinkSource();
    ~EasyLinkSource() override;

    // Non-copyable, non-movable: it owns a process-wide hardware/callback
    // registration, so duplicating it makes no sense.
    EasyLinkSource(const EasyLinkSource &) = delete;
    EasyLinkSource &operator=(const EasyLinkSource &) = delete;
    EasyLinkSource(EasyLinkSource &&) = delete;
    EasyLinkSource &operator=(EasyLinkSource &&) = delete;

    void setFrameHandler(FrameHandler handler) override;
    bool start() override;
    void stop() override;
    bool isRunning() const override;

    // --- LED control (real hardware only) --------------------------------
    //
    // The SDK lights squares via cl_led(const char *leds[8]): 8 strings of 8
    // chars, row 8 first .. row 1 last, file a .. file h, '1' = lit, '0' = off.
    // These helpers wrap that so callers work in algebraic squares ("e4") and
    // never touch the SDK's array format.
    //
    // All are no-ops that return false if the board is not running.

    // Light exactly the given squares (e.g. {"e2", "e4"}), turning every other
    // square off. Passing an empty list clears the board (same as clearLeds).
    bool setLedSquares(const std::vector<std::string> &squares);

    // Turn all LEDs off.
    bool clearLeds();

  private:
    // The static trampoline the SDK calls; forwards to instance_. Carries the
    // SDK ABI so it is assignable to cl_realtimeCallback.
    static void ABI onRealtimeData(const char *fen, std::size_t len);

    // Instance-side handling of a single SDK frame.
    void dispatchFrame(const char *fen, std::size_t len);

    // Parse an algebraic square ("a1".."h8") into LED-grid row/col, where
    // row 0 = rank 8 and col 0 = file a (matching the cl_led layout). Returns
    // false if the string is not a valid square.
    static bool squareToRowCol(const std::string &sq, int &row, int &col);

    FrameHandler handler_;
    bool running_ = false;

    // The one live instance the trampoline forwards to. Set in start(),
    // cleared in stop()/dtor.
    static EasyLinkSource *instance_;
};

#endif // DRIVER_EASYLINK_SOURCE_H
