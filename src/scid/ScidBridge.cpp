// ScidBridge.cpp
//
// Implementation of the scid-side protocol. See ScidBridge.h for the contract.
// Behaviour mirrors the project's fake_board.py, which is confirmed working
// against the patched scidCommunity build.

#include "scid/ScidBridge.h"

#include <cctype>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace {

// Trim leading/trailing ASCII whitespace, matching Python's str.strip() as
// used by the harness (it stripped every line before dispatching).
std::string strip(const std::string &s) {
    const char *ws = " \t\r\n\f\v";
    const auto first = s.find_first_not_of(ws);
    if (first == std::string::npos) {
        return "";
    }
    const auto last = s.find_last_not_of(ws);
    return s.substr(first, last - first + 1);
}

} // namespace

ScidBridge::ScidBridge() = default;

void ScidBridge::announceReady() {
    emit("info string " + initMessage_);
}

void ScidBridge::runReadLoop() {
    std::string line;
    // std::getline blocks until a line or EOF. EOF (scid closed the pipe) ends
    // the loop just like an explicit "quit".
    while (std::getline(std::cin, line)) {
        const std::string cmd = strip(line);
        if (cmd.empty()) {
            continue;
        }
        handleCommand(cmd);
        if (quit_.load()) {
            break;
        }
    }
    // Reaching here means EOF or quit; make sure the flag is set so other
    // subsystems can wind down.
    quit_.store(true);
}

void ScidBridge::handleCommand(const std::string &line) {
    if (line == "xboard") {
        // Match the harness's exact spacing.
        emit("info Engine mode    : xboard");
    } else if (line == "getposition") {
        std::string fen;
        {
            std::lock_guard<std::mutex> lock(fenMutex_);
            fen = currentFen_;
        }
        emit("info FEN " + fen);
    } else if (line == "getclock") {
        // Intentionally ignored (no reply), as in the harness.
    } else if (line == "sysinfo") {
        emit("info string " + sysInfo_);
    } else if (line.rfind("enginemove ", 0) == 0) {
        // Engine-play: scid announces the engine's reply. Forward the UCI to
        // the registered handler (main lights it and arms the pending-move
        // gate). We strip in case of trailing whitespace; the leading token is
        // exactly "enginemove " (11 chars).
        const std::string uci = strip(line.substr(11));
        if (!uci.empty() && engineMoveHandler_) {
            engineMoveHandler_(uci);
        }
    } else if (line == "hints" || line.rfind("hints ", 0) == 0) {
        // "hints <uci> <uci> ..." -- booked continuations from the current
        // position (mainline first). Bare "hints" = empty set = clear. Parse
        // into a vector and forward; the LED meaning lives in main.
        std::vector<std::string> moves;
        if (line.size() > 6) {
            std::string rest = line.substr(6);
            std::size_t i = 0;
            while (i < rest.size()) {
                while (i < rest.size() &&
                       std::isspace(static_cast<unsigned char>(rest[i]))) {
                    ++i;
                }
                std::size_t start = i;
                while (i < rest.size() &&
                       !std::isspace(static_cast<unsigned char>(rest[i]))) {
                    ++i;
                }
                if (i > start) {
                    moves.push_back(rest.substr(start, i - start));
                }
            }
        }
        if (hintsHandler_) {
            hintsHandler_(moves);
        }
    } else if (line == "quit") {
        quit_.store(true);
    }
    // Any other command is ignored: this is an input engine, so most GUI
    // chatter does not apply to us.
}

void ScidBridge::sendMove(const std::string &uci) {
    emit("move " + uci);
}

void ScidBridge::sendTakeback() {
    emit("takeback");
}

void ScidBridge::sendForward() {
    emit("forward");
}

void ScidBridge::sendConfirmMove(const std::string &uci) {
    emit("confirmmove " + uci);
}

void ScidBridge::setCurrentFen(const std::string &fullFen) {
    std::lock_guard<std::mutex> lock(fenMutex_);
    currentFen_ = fullFen;
}

void ScidBridge::setInitMessage(std::string msg) {
    initMessage_ = std::move(msg);
}

void ScidBridge::setSysInfo(std::string info) {
    sysInfo_ = std::move(info);
}

void ScidBridge::emit(const std::string &line) {
    // Single choke point: serialise writes so move lines (from the board
    // thread) never interleave with protocol replies (from the read loop),
    // and flush per line because scid reads line-by-line.
    std::lock_guard<std::mutex> lock(outMutex_);
    std::cout << line << "\n" << std::flush;
}
