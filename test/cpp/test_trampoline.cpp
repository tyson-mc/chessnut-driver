// test/cpp/test_trampoline.cpp
//
// Exercises the EasyLinkSource callback trampoline WITHOUT the SDK or a board.
//
// WHAT THIS TESTS (and why)
// -------------------------
// EasyLinkSource hands the SDK a bare C function pointer (onRealtimeData) that
// forwards to the live instance's dispatchFrame, which in turn copies the
// pointer+length frame into a std::string and calls the registered handler.
// The SDK calls this on its own thread with a calling convention (ABI/__cdecl
// on Windows). None of that can be exercised by the existing detector tests,
// and start() can't run without a board (cl_connect() returns 0 -- confirmed).
//
// So we test the trampoline the way the SDK would, by invoking the static
// function directly, plus a COMPILE-TIME check that the function is actually
// assignable to the SDK's callback type (this is the real risk: an ABI or
// signature mismatch is a compile error here, caught before it ever reaches
// hardware).
//
// ACCESS
// ------
// onRealtimeData / dispatchFrame / instance_ are private. The SDK reaches
// onRealtimeData via a raw pointer (privacy is irrelevant to a pointer), but a
// test cannot name a private member. EasyLinkSource therefore declares this
// test struct a friend (see EasyLinkSource.h). The friend hook is test-only and
// adds nothing to the production runtime.
//
// NO cl_* CALLS
// -------------
// This test never calls any cl_* SDK function -- only the trampoline and
// dispatch paths, which are pure C++. It links the SDK lib (because
// EasyLinkSource.cpp references the symbols) but never invokes the board, so it
// runs with no hardware attached.

#include "board/EasyLinkSource.h"

#include <cstddef>
#include <iostream>
#include <string>
#include <type_traits>
#include <vector>

// ---------------------------------------------------------------------------
// Friend test harness. Named EasyLinkSourceTest to match the friend
// declaration in EasyLinkSource.h. Gives the test controlled access to the
// private trampoline, dispatch, and instance pointer.
// ---------------------------------------------------------------------------
struct EasyLinkSourceTest {
    // Call the static trampoline exactly as the SDK would.
    static void fireTrampoline(const char *fen, std::size_t len) {
        EasyLinkSource::onRealtimeData(fen, len);
    }

    // Set/clear the live-instance pointer the trampoline forwards to. Normally
    // start()/stop() manage this; the test drives it directly so it never needs
    // the SDK.
    static void setInstance(EasyLinkSource *p) { EasyLinkSource::instance_ = p; }
    static EasyLinkSource *getInstance() { return EasyLinkSource::instance_; }

    // Compile-time proof the trampoline is assignable to the SDK callback type.
    // If the ABI/signature ever drifts, this static_assert fails to compile --
    // which is exactly the failure we want surfaced at build time, not on the
    // board. (cl_realtimeCallback comes in via easy_link_c.h, included by
    // EasyLinkSource.h.)
    static void abiContract() {
        static_assert(
            std::is_assignable<cl_realtimeCallback &,
                               decltype(&EasyLinkSource::onRealtimeData)>::value,
            "onRealtimeData must be assignable to cl_realtimeCallback "
            "(ABI/signature mismatch)");
    }
};

namespace {

int g_failures = 0;

void check(bool cond, const std::string &what) {
    if (cond) {
        std::cout << "  PASS: " << what << "\n";
    } else {
        std::cout << "  FAIL: " << what << "\n";
        ++g_failures;
    }
}

// A small helper that captures frames delivered to a handler.
struct Capture {
    std::vector<std::string> frames;
    void operator()(const std::string &f) { frames.push_back(f); }
};

} // namespace

int main() {
    std::cout << "test_trampoline\n";

    // -- ABI contract (compile-time; calling it just documents intent) -------
    EasyLinkSourceTest::abiContract();
    std::cout << "[abi] trampoline is assignable to cl_realtimeCallback "
                 "(compiled OK)\n";

    // -----------------------------------------------------------------------
    // 1. Happy path: a frame fired through the trampoline reaches the handler,
    //    copied exactly to 'len' bytes.
    // -----------------------------------------------------------------------
    std::cout << "[1] forwarding to the live instance\n";
    {
        EasyLinkSource src;
        Capture cap;
        src.setFrameHandler([&](const std::string &f) { cap(f); });
        EasyLinkSourceTest::setInstance(&src);

        const std::string fen =
            "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR";
        EasyLinkSourceTest::fireTrampoline(fen.data(), fen.size());

        check(cap.frames.size() == 1, "exactly one frame delivered");
        check(!cap.frames.empty() && cap.frames[0] == fen,
              "delivered frame matches the source bytes");

        EasyLinkSourceTest::setInstance(nullptr);
    }

    // -----------------------------------------------------------------------
    // 2. Length is honoured: the string is sized to 'len', NOT to a NUL. We
    //    pass a buffer with trailing garbage after 'len' and expect only the
    //    first 'len' bytes to come through.
    // -----------------------------------------------------------------------
    std::cout << "[2] copies exactly len bytes (no NUL dependence)\n";
    {
        EasyLinkSource src;
        Capture cap;
        src.setFrameHandler([&](const std::string &f) { cap(f); });
        EasyLinkSourceTest::setInstance(&src);

        // No NUL terminator within the intended range; extra bytes follow.
        const char buf[] = {'a', 'b', 'c', 'X', 'Y'};
        EasyLinkSourceTest::fireTrampoline(buf, 3); // only "abc"

        check(cap.frames.size() == 1, "one frame delivered");
        check(!cap.frames.empty() && cap.frames[0] == std::string("abc"),
              "exactly len bytes copied, trailing bytes ignored");
        check(!cap.frames.empty() && cap.frames[0].size() == 3,
              "resulting string length == len");

        EasyLinkSourceTest::setInstance(nullptr);
    }

    // -----------------------------------------------------------------------
    // 3. Null instance: a callback that fires after teardown (instance_ ==
    //    nullptr) must be dropped silently, not crash.
    // -----------------------------------------------------------------------
    std::cout << "[3] null instance: late callback is dropped, no crash\n";
    {
        EasyLinkSourceTest::setInstance(nullptr);
        const std::string fen = "8/8/8/8/8/8/8/8";
        // If this dereferences a null instance, the test crashes (which is the
        // failure). Surviving the call is the pass.
        EasyLinkSourceTest::fireTrampoline(fen.data(), fen.size());
        check(true, "survived trampoline with null instance");
    }

    // -----------------------------------------------------------------------
    // 4. No handler registered: dispatch must no-op (frames before
    //    setFrameHandler are silently ignored).
    // -----------------------------------------------------------------------
    std::cout << "[4] no handler: frame is ignored, no crash\n";
    {
        EasyLinkSource src; // no setFrameHandler call
        EasyLinkSourceTest::setInstance(&src);
        const std::string fen = "8/8/8/8/8/8/8/8";
        EasyLinkSourceTest::fireTrampoline(fen.data(), fen.size());
        check(true, "survived trampoline with no handler set");
        EasyLinkSourceTest::setInstance(nullptr);
    }

    // -----------------------------------------------------------------------
    // 5. Empty / null frame guards: len == 0 and fen == nullptr are dropped
    //    (dispatchFrame warns and returns).
    // -----------------------------------------------------------------------
    std::cout << "[5] empty and null frames are guarded\n";
    {
        EasyLinkSource src;
        Capture cap;
        src.setFrameHandler([&](const std::string &f) { cap(f); });
        EasyLinkSourceTest::setInstance(&src);

        EasyLinkSourceTest::fireTrampoline("anything", 0); // len 0
        EasyLinkSourceTest::fireTrampoline(nullptr, 5);    // null ptr

        check(cap.frames.empty(),
              "no frame delivered for len==0 or null pointer");

        EasyLinkSourceTest::setInstance(nullptr);
    }

    // -----------------------------------------------------------------------
    // 6. Re-targeting: the trampoline forwards to whichever instance is
    //    currently live. (Documents the single-instance contract.)
    // -----------------------------------------------------------------------
    std::cout << "[6] trampoline follows the current live instance\n";
    {
        EasyLinkSource a;
        EasyLinkSource b;
        Capture ca, cb;
        a.setFrameHandler([&](const std::string &f) { ca(f); });
        b.setFrameHandler([&](const std::string &f) { cb(f); });

        EasyLinkSourceTest::setInstance(&a);
        EasyLinkSourceTest::fireTrampoline("aaaa", 4);

        EasyLinkSourceTest::setInstance(&b);
        EasyLinkSourceTest::fireTrampoline("bbbb", 4);

        check(ca.frames.size() == 1 && ca.frames[0] == "aaaa",
              "instance A received only its frame");
        check(cb.frames.size() == 1 && cb.frames[0] == "bbbb",
              "instance B received only its frame");

        EasyLinkSourceTest::setInstance(nullptr);
    }

    std::cout << (g_failures == 0
                      ? "ALL TRAMPOLINE TESTS PASSED\n"
                      : "TRAMPOLINE TESTS FAILED\n");
    return g_failures == 0 ? 0 : 1;
}
