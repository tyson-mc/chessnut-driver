"""
verify_inputengine.py
Automated test script for Scid Input Engine protocol + takeback patch.

Connects to the fake_board.py control server on localhost:9999 and plays
a scripted sequence of moves, takebacks, and variations, then prints a
summary of what was sent and what Scid should have recorded.

Usage:
    1. Start Scid with fake_board.py connected as Input Engine
    2. Run this script in a second PowerShell window:
           python verify_inputengine.py

The script sends moves with delays so you can watch the Scid board update
in real time. At the end it prints the expected PGN for you to compare
against what Scid actually recorded (File -> Export or copy from PGN window).
"""

import socket
import time
import sys

HOST = 'localhost'
PORT = 9999
DELAY = 1.5  # seconds between moves - increase if Scid is slow to respond


def send(msg: str):
    """Send a single command to fake_board.py control server."""
    try:
        tcp = socket.create_connection((HOST, PORT), timeout=5)
        writer = tcp.makefile('w')
        writer.write(msg + '\n')
        writer.flush()
        time.sleep(0.1)
        tcp.close()
        print(f"  SENT: {msg}")
    except ConnectionRefusedError:
        print(f"ERROR: Could not connect to {HOST}:{PORT}")
        print("Make sure fake_board.py is running and Scid is connected.")
        sys.exit(1)


def step(description: str, command: str):
    print(f"\n--- {description} ---")
    send(command)
    time.sleep(DELAY)


def main():
    print("=" * 60)
    print("Scid Input Engine Verification Script")
    print("=" * 60)
    print(f"\nConnecting to fake_board control server at {HOST}:{PORT}")
    print("Watch the Scid board as moves are played...\n")
    time.sleep(1)

    # ── Phase 1: Basic move entry ─────────────────────────────────────
    print("\n[PHASE 1] Basic move entry - playing e4 e5 Nf3")

    step("White plays e4", "move e2e4")
    step("Black plays e5", "move e7e5")
    step("White plays Nf3", "move g1f3")

    # ── Phase 2: Takeback ─────────────────────────────────────────────
    print("\n[PHASE 2] Takeback - undoing Nf3")

    step("Takeback Nf3 (back to after e5)", "takeback")

    print("\n  Expected: board shows position after 1.e4 e5, White to move")
    time.sleep(1)

    # ── Phase 3: Variation creation ───────────────────────────────────
    print("\n[PHASE 3] Variation - White plays Nc3 instead of Nf3")

    step("White plays Nc3 (creates variation)", "move b1c3")
    step("Black plays Nf6", "move g8f6")

    # ── Phase 4: Takeback out of variation ────────────────────────────
    print("\n[PHASE 4] Takeback out of variation")

    step("Takeback Nf6", "takeback")
    step("Takeback Nc3 (should exit variation to mainline)", "takeback")

    print("\n  Expected: back to mainline after 1.e4 e5, White to move")
    time.sleep(1)

    # ── Phase 5: Continue mainline ────────────────────────────────────
    print("\n[PHASE 5] Continue - play Nf3 on mainline")

    step("White plays Nf3", "move g1f3")
    step("Black plays Nc6", "move b8c6")
    step("White plays Bb5 (Ruy Lopez)", "move f1b5")

    # ── Phase 6: Multiple takebacks ───────────────────────────────────
    print("\n[PHASE 6] Multiple takebacks - undo last 2 moves")

    step("Takeback Bb5", "takeback")
    step("Takeback Nc6", "takeback")

    print("\n  Expected: position after 1.e4 e5 2.Nf3, Black to move")
    time.sleep(1)

    # ── Phase 7: Final moves ──────────────────────────────────────────
    print("\n[PHASE 7] Final moves to end position")

    step("Black plays Nc6", "move b8c6")
    step("White plays Bb5", "move f1b5")
    step("Black plays a6", "move a7a6")

    # ── Summary ───────────────────────────────────────────────────────
    print("\n" + "=" * 60)
    print("VERIFICATION COMPLETE")
    print("=" * 60)
    print("""
Expected final PGN in Scid:

  1. e4 e5 2. Nf3 ( 2. Nc3 Nf6 ) 2... Nc6 3. Bb5 a6 *

Check this against Scid's PGN window (Windows -> PGN window).

What to verify:
  [x] Moves entered correctly on the board
  [x] Takeback undid moves correctly
  [x] Nc3 Nf6 appears as a VARIATION in parentheses
  [x] Mainline continues with Nf3 Nc6 Bb5 a6
  [x] No illegal move errors in the Input Engine Console

If the PGN matches, the takeback patch is working correctly.
""")


if __name__ == "__main__":
    main()
