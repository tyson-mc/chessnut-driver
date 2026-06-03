// Debouncer.cpp -- see Debouncer.h for the design rationale.

#include "board/Debouncer.h"

#include <utility>

Debouncer::Debouncer(std::chrono::milliseconds quietPeriod)
    : quiet_(quietPeriod) {}

void Debouncer::onFrame(const std::string &placement, TimePoint now) {
    if (havePending_ && placement == pending_) {
        // Same candidate still showing; the quiet timer keeps running from when
        // it first appeared. Nothing to restart.
        return;
    }
    // A new (or changed) candidate: (re)start its quiet timer.
    havePending_ = true;
    pending_ = placement;
    pendingSince_ = now;
    // It may already qualify if quiet_ is zero; let tick decide.
    maybeEmit(now);
}

void Debouncer::tick(TimePoint now) { maybeEmit(now); }

void Debouncer::maybeEmit(TimePoint now) {
    if (!havePending_) {
        return;
    }
    if (now - pendingSince_ < quiet_) {
        return; // not quiet long enough yet
    }
    // Settled. Emit only if it differs from what we last emitted, so a board
    // that re-reports the same stable position doesn't produce duplicate moves.
    if (!haveEmitted_ || pending_ != lastEmitted_) {
        lastEmitted_ = pending_;
        haveEmitted_ = true;
        if (handler_) {
            handler_(pending_);
        }
    }
    havePending_ = false;
}
