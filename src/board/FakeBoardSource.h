// FakeBoardSource.h
//
// A BoardSource that needs no hardware. Instead of the SDK, it feeds placement
// frames you push into it -- e.g. the frames board_sim emits -- straight to the
// registered handler. This is what lets the entire pipeline (debouncer ->
// detector -> scid bridge) run and be tested before the real board arrives.
//
// It is a drop-in for EasyLinkSource: main.cpp can construct either behind the
// BoardSource interface and the rest of the driver cannot tell the difference.

#ifndef DRIVER_FAKE_BOARD_SOURCE_H
#define DRIVER_FAKE_BOARD_SOURCE_H

#include "board/BoardSource.h"

#include <string>
#include <utility>

class FakeBoardSource : public BoardSource {
  public:
    void setFrameHandler(FrameHandler handler) override {
        handler_ = std::move(handler);
    }
    bool start() override {
        running_ = true;
        return true;
    }
    void stop() override { running_ = false; }
    bool isRunning() const override { return running_; }

    // Push a single raw frame as if the board reported it.
    void pushFrame(const std::string &placement) {
        if (running_ && handler_) {
            handler_(placement);
        }
    }

  private:
    FrameHandler handler_;
    bool running_ = false;
};

#endif // DRIVER_FAKE_BOARD_SOURCE_H
