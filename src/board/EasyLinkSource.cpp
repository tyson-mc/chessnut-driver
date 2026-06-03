// EasyLinkSource.cpp
//
// Implementation of the hardware-backed BoardSource. See EasyLinkSource.h for
// the design rationale (especially the trampoline + single-instance pattern).

#include "board/EasyLinkSource.h"

#include <spdlog/spdlog.h>

#include <string>
#include <utility>

// Definition of the static instance pointer. The trampoline reads this to find
// the live object to forward callbacks to.
EasyLinkSource *EasyLinkSource::instance_ = nullptr;

EasyLinkSource::EasyLinkSource() = default;

EasyLinkSource::~EasyLinkSource() {
    // Ensure we tear down hardware state and detach the trampoline even if the
    // caller forgot to stop() explicitly.
    stop();
}

void EasyLinkSource::setFrameHandler(FrameHandler handler) {
    handler_ = std::move(handler);
}

bool EasyLinkSource::start() {
    if (running_) {
        // Already live; nothing to do.
        return true;
    }

    if (instance_ != nullptr && instance_ != this) {
        // Another EasyLinkSource already owns the SDK callback. The
        // single-instance assumption has been violated.
        spdlog::error("EasyLinkSource: another instance is already running; "
                      "only one board source is supported.");
        return false;
    }

    // Publish ourselves as the live instance BEFORE registering the callback,
    // so a callback that fires immediately has a valid target.
    instance_ = this;

    // 1. Connect over HID. Per the SDK, if the board is not yet plugged in this
    //    can still succeed and the board attaches when connected; a return of 0
    //    indicates failure.
    if (cl_connect() == 0) {
        spdlog::error("EasyLinkSource: cl_connect() failed.");
        instance_ = nullptr;
        return false;
    }

    // 2. Register the trampoline. Must be assignable to cl_realtimeCallback;
    //    onRealtimeData carries the SDK ABI so the types match.
    cl_set_readtime_callback(&EasyLinkSource::onRealtimeData);

    // 3. Enter real-time mode. Only after this does the board stream FEN
    //    frames to the callback. Returns 0 on failure.
    if (cl_switch_real_time_mode() == 0) {
        spdlog::error("EasyLinkSource: cl_switch_real_time_mode() failed.");
        cl_set_readtime_callback(nullptr);
        cl_disconnect();
        instance_ = nullptr;
        return false;
    }

    running_ = true;
    spdlog::info("EasyLinkSource: started, real-time mode active.");
    return true;
}

void EasyLinkSource::stop() {
    if (!running_) {
        // Make sure we still relinquish the instance slot if we grabbed it in a
        // failed start() (defensive; start() already cleans up on its paths).
        if (instance_ == this) {
            instance_ = nullptr;
        }
        return;
    }

    // Detach the callback first so no frame can arrive mid-teardown, then drop
    // the connection.
    cl_set_readtime_callback(nullptr);
    cl_disconnect();

    running_ = false;
    if (instance_ == this) {
        instance_ = nullptr;
    }
    spdlog::info("EasyLinkSource: stopped.");
}

bool EasyLinkSource::isRunning() const {
    return running_;
}

// --- callback path ---------------------------------------------------------

void ABI EasyLinkSource::onRealtimeData(const char *fen, std::size_t len) {
    // Static context: route to the live instance. If we have already torn down
    // (instance_ == nullptr) a late callback is simply dropped.
    EasyLinkSource *self = instance_;
    if (self != nullptr) {
        self->dispatchFrame(fen, len);
    }
}

void EasyLinkSource::dispatchFrame(const char *fen, std::size_t len) {
    if (handler_ == nullptr) {
        // No consumer registered; nothing to do. (Frames before setFrameHandler
        // are silently ignored.)
        return;
    }
    if (fen == nullptr || len == 0) {
        spdlog::warn("EasyLinkSource: received empty frame; ignoring.");
        return;
    }

    // The SDK gives us a pointer + length. Copy into a std::string sized
    // exactly to len so we do not depend on NUL-termination, then hand it off.
    handler_(std::string(fen, len));
}
