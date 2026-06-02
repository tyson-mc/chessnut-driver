"""
play_game.py
Plays the full mainline first, then navigates back to insert variations.
This ensures the mainline is always the mainline in Scid's PGN.

Strategy:
  1. Play entire mainline to checkmate
  2. Navigate back move by move using takeback
  3. Insert each variation at the correct point
  4. Takeback the variation moves to return to mainline position
  5. Navigate forward on mainline to next variation point
  6. Repeat

Usage:
    python play_game.py
"""

import socket
import time
import sys

HOST = 'localhost'
PORT = 9999
DELAY = 1.2


def send(msg):
    try:
        tcp = socket.create_connection((HOST, PORT), timeout=5)
        writer = tcp.makefile('w')
        writer.write(msg + '\n')
        writer.flush()
        time.sleep(0.1)
        tcp.close()
    except ConnectionRefusedError:
        print(f"ERROR: Could not connect to {HOST}:{PORT}")
        sys.exit(1)


def move(uci, san):
    print(f"  {san:<25} ({uci})")
    send(f"move {uci}")
    time.sleep(DELAY)


def takeback(description=""):
    label = f"  [takeback] {description}" if description else "  [takeback]"
    print(label)
    send("takeback")
    time.sleep(DELAY)


def forward(description=""):
    """Navigate forward one move on mainline."""
    label = f"  [forward] {description}" if description else "  [forward]"
    print(label)
    send("forward")
    time.sleep(DELAY)


def section(title):
    print(f"\n{'─' * 55}")
    print(f"  {title}")
    print(f"{'─' * 55}")


def main():
    print("=" * 55)
    print("  Giuoco Piano - Mainline first, then variations")
    print("=" * 55)
    time.sleep(1)

    # ════════════════════════════════════════════════════
    # PHASE 1: Full mainline
    # ════════════════════════════════════════════════════
    section("PHASE 1: Playing full mainline")

    move("e2e4", "1. e4")
    move("e7e5", "1... e5")
    move("g1f3", "2. Nf3")
    move("b8c6", "2... Nc6")
    move("f1c4", "3. Bc4")
    move("f8c5", "3... Bc5")
    move("c2c3", "4. c3")
    move("d8e7", "4... Qe7")
    move("e1g1", "5. O-O")
    move("d7d6", "5... d6")
    move("d2d4", "6. d4")
    move("c5b6", "6... Bb6")
    move("a2a4", "7. a4")
    move("a7a6", "7... a6")
    move("a4a5", "8. a5")
    move("b6a7", "8... Ba7")
    move("h2h3", "9. h3")
    move("g8f6", "9... Nf6")
    move("d4e5", "10. dxe5")
    move("f6e5", "10... Nxe5")
    move("f3e5", "11. Nxe5")
    move("e7e5", "11... Qxe5")
    move("b1d2", "12. Nd2")
    move("a7h3", "12... Bxh3")
    move("g2h3", "13. gxh3")
    move("e5g3", "13... Qg3+")
    move("g1h1", "14. Kh1")
    move("g3h3", "14... Qxh3+")
    move("h1g1", "15. Kg1")
    move("c6g4", "15... Ng4")
    move("d2f3", "16. Nf3")
    move("h3g3", "16... Qg3+")
    move("g1h1", "17. Kh1")
    move("a7f2", "17... Bxf2")
    move("f1f2", "18. Rxf2")
    move("g4f2", "18... Nxf2#")

    print("\n  Mainline complete. Now inserting variations...")
    time.sleep(2)

    # ════════════════════════════════════════════════════
    # PHASE 2: Variation after 18.Rxf2 — 18.Bxf7+
    # Navigate back 1 move (undo Rxf2), insert variation,
    # takeback variation, forward to end
    # ════════════════════════════════════════════════════
    section("PHASE 2: Variation 18.Bxf7+ (navigate back 2 from end)")
    takeback("undo Nxf2# - back to after 18.Rxf2")
    takeback("undo Rxf2  - back to after 17...Bxf2")

    section("Insert variation: 18.Bxf7+ Kxf7 19.Qd5+ Ke7 20.Bg5+ Kd7 21.Qf5+ Kc6")
    move("c4f7",  "18. Bxf7+   (variation)")
    move("e8f7",  "18... Kxf7")
    move("d1d5",  "19. Qd5+")
    move("f7e7",  "19... Ke7")
    move("c1g5",  "20. Bg5+")
    move("e7d7",  "20... Kd7")
    move("d5f5",  "21. Qf5+")
    move("d7c6",  "21... Kc6")

    section("Takeback variation, return to mainline")
    for i in range(8):
        takeback()

    move("f1f2",  "18. Rxf2    (mainline)")
    move("g4f2",  "18... Nxf2#")

    # ════════════════════════════════════════════════════
    # PHASE 3: Variation after 15...Ng4 — 16.Re1
    # Navigate back to after 15...Ng4
    # ════════════════════════════════════════════════════
    section("PHASE 3: Variation 16.Re1 Bxf2#")
    takeback("undo Nxf2#")
    takeback("undo Rxf2")
    takeback("undo Bxf2")
    takeback("undo Kh1")
    takeback("undo Qg3+")
    takeback("undo Nf3  - back to after 15...Ng4")

    section("Insert variation: 16.Re1 Bxf2#")
    move("f1e1",  "16. Re1     (variation)")
    move("a7f2",  "16... Bxf2#")

    section("Takeback variation, return to mainline")
    takeback("undo Bxf2#")
    takeback("undo Re1")

    move("d2f3",  "16. Nf3     (mainline)")
    move("h3g3",  "16... Qg3+")
    move("g1h1",  "17. Kh1")
    move("a7f2",  "17... Bxf2")
    move("f1f2",  "18. Rxf2")
    move("g4f2",  "18... Nxf2#")

    # ════════════════════════════════════════════════════
    # PHASE 4: Variation after 12.Nd2 — 12...Nxe4
    # Navigate back to after 12.Nd2
    # ════════════════════════════════════════════════════
    section("PHASE 4: Variation 12...Nxe4 13.Nxe4 Qxe4 14.Re1")
    takeback("undo Nxf2#")
    takeback("undo Rxf2")
    takeback("undo Bxf2")
    takeback("undo Kh1")
    takeback("undo Qg3+")
    takeback("undo Nf3")
    takeback("undo Ng4")
    takeback("undo Kg1")
    takeback("undo Qxh3+")
    takeback("undo Kh1")
    takeback("undo Qg3+")
    takeback("undo gxh3")
    takeback("undo Bxh3  - back to after 12.Nd2")

    section("Insert variation: 12...Nxe4 13.Nxe4 Qxe4 14.Re1")
    move("c6e4",  "12... Nxe4  (variation)")
    move("d2e4",  "13. Nxe4")
    move("e5e4",  "13... Qxe4")
    move("f1e1",  "14. Re1")

    section("Takeback variation, return to mainline")
    takeback("undo Re1")
    takeback("undo Qxe4")
    takeback("undo Nxe4")
    takeback("undo Nxe4")

    move("a7h3",  "12... Bxh3  (mainline)")
    move("g2h3",  "13. gxh3")
    move("e5g3",  "13... Qg3+")
    move("g1h1",  "14. Kh1")
    move("g3h3",  "14... Qxh3+")
    move("h1g1",  "15. Kg1")
    move("c6g4",  "15... Ng4")
    move("d2f3",  "16. Nf3")
    move("h3g3",  "16... Qg3+")
    move("g1h1",  "17. Kh1")
    move("a7f2",  "17... Bxf2")
    move("f1f2",  "18. Rxf2")
    move("g4f2",  "18... Nxf2#")

    # ════════════════════════════════════════════════════
    # PHASE 5: Variation after 8.a5 — 8...Nxa5
    # Navigate back to after 8.a5
    # ════════════════════════════════════════════════════
    section("PHASE 5: Variation 8...Nxa5")
    takeback("undo Nxf2#")
    takeback("undo Rxf2")
    takeback("undo Bxf2")
    takeback("undo Kh1")
    takeback("undo Qg3+")
    takeback("undo Nf3")
    takeback("undo Ng4")
    takeback("undo Kg1")
    takeback("undo Qxh3+")
    takeback("undo Kh1")
    takeback("undo Qg3+")
    takeback("undo gxh3")
    takeback("undo Bxh3")
    takeback("undo Nd2")
    takeback("undo Qxe5")
    takeback("undo Nxe5")
    takeback("undo Nxe5")
    takeback("undo dxe5")
    takeback("undo Nf6")
    takeback("undo h3")
    takeback("undo Ba7  - back to after 8.a5")

    section("Insert variation: 8...Nxa5 9.Rxa5 Bxa5 10.Qa4+ b5 11.Bxb5+ axb5 12.Qxb5+ Bd7 13.Qb7 Qd8 14.dxe5")
    move("c6a5",  "8... Nxa5   (variation)")
    move("a1a5",  "9. Rxa5")
    move("b6a5",  "9... Bxa5")
    move("d1a4",  "10. Qa4+")
    move("b7b5",  "10... b5")
    move("c4b5",  "11. Bxb5+")
    move("a6b5",  "11... axb5")
    move("a4b5",  "12. Qxb5+")
    move("c8d7",  "12... Bd7")
    move("b5b7",  "13. Qb7")
    move("e7d8",  "13... Qd8")
    move("d4e5",  "14. dxe5")

    section("Takeback variation, return to mainline")
    for i in range(11):
        takeback()

    move("b6a7",  "8... Ba7    (mainline)")
    move("h2h3",  "9. h3")
    move("g8f6",  "9... Nf6")
    move("d4e5",  "10. dxe5")
    move("f6e5",  "10... Nxe5")
    move("f3e5",  "11. Nxe5")
    move("e7e5",  "11... Qxe5")
    move("b1d2",  "12. Nd2")
    move("a7h3",  "12... Bxh3")
    move("g2h3",  "13. gxh3")
    move("e5g3",  "13... Qg3+")
    move("g1h1",  "14. Kh1")
    move("g3h3",  "14... Qxh3+")
    move("h1g1",  "15. Kg1")
    move("c6g4",  "15... Ng4")
    move("d2f3",  "16. Nf3")
    move("h3g3",  "16... Qg3+")
    move("g1h1",  "17. Kh1")
    move("a7f2",  "17... Bxf2")
    move("f1f2",  "18. Rxf2")
    move("g4f2",  "18... Nxf2#")

    # ════════════════════════════════════════════════════
    # PHASE 6: Variation after 8.a5 — 8...Bxa5
    # Navigate back to after 8.a5
    # ════════════════════════════════════════════════════
    section("PHASE 6: Variation 8...Bxa5 9.d5 Nd8 10.Rxa5")
    takeback("undo Nxf2#")
    takeback("undo Rxf2")
    takeback("undo Bxf2")
    takeback("undo Kh1")
    takeback("undo Qg3+")
    takeback("undo Nf3")
    takeback("undo Ng4")
    takeback("undo Kg1")
    takeback("undo Qxh3+")
    takeback("undo Kh1")
    takeback("undo Qg3+")
    takeback("undo gxh3")
    takeback("undo Bxh3")
    takeback("undo Nd2")
    takeback("undo Qxe5")
    takeback("undo Nxe5")
    takeback("undo Nxe5")
    takeback("undo dxe5")
    takeback("undo Nf6")
    takeback("undo h3")
    takeback("undo Ba7  - back to after 8.a5")

    section("Insert variation: 8...Bxa5 9.d5 Nd8 10.Rxa5")
    move("b6a5",  "8... Bxa5   (variation)")
    move("d4d5",  "9. d5")
    move("c6d8",  "9... Nd8")
    move("a1a5",  "10. Rxa5")

    section("Takeback variation, return to mainline")
    takeback("undo Rxa5")
    takeback("undo Nd8")
    takeback("undo d5")
    takeback("undo Bxa5")

    move("b6a7",  "8... Ba7    (mainline)")
    move("h2h3",  "9. h3")
    move("g8f6",  "9... Nf6")
    move("d4e5",  "10. dxe5")
    move("f6e5",  "10... Nxe5")
    move("f3e5",  "11. Nxe5")
    move("e7e5",  "11... Qxe5")
    move("b1d2",  "12. Nd2")
    move("a7h3",  "12... Bxh3")
    move("g2h3",  "13. gxh3")
    move("e5g3",  "13... Qg3+")
    move("g1h1",  "14. Kh1")
    move("g3h3",  "14... Qxh3+")
    move("h1g1",  "15. Kg1")
    move("c6g4",  "15... Ng4")
    move("d2f3",  "16. Nf3")
    move("h3g3",  "16... Qg3+")
    move("g1h1",  "17. Kh1")
    move("a7f2",  "17... Bxf2")
    move("f1f2",  "18. Rxf2")
    move("g4f2",  "18... Nxf2#")

    # ════════════════════════════════════════════════════
    # PHASE 7: Variation after 2...Nc6 — 3.Bb5
    # Navigate all the way back to after 2...Nc6
    # ════════════════════════════════════════════════════
    section("PHASE 7: Variation 3.Bb5 Nf6 4.O-O")
    takeback("undo Nxf2#")
    takeback("undo Rxf2")
    takeback("undo Bxf2")
    takeback("undo Kh1")
    takeback("undo Qg3+")
    takeback("undo Nf3")
    takeback("undo Ng4")
    takeback("undo Kg1")
    takeback("undo Qxh3+")
    takeback("undo Kh1")
    takeback("undo Qg3+")
    takeback("undo gxh3")
    takeback("undo Bxh3")
    takeback("undo Nd2")
    takeback("undo Qxe5")
    takeback("undo Nxe5")
    takeback("undo Nxe5")
    takeback("undo dxe5")
    takeback("undo Nf6")
    takeback("undo h3")
    takeback("undo Ba7")
    takeback("undo a5")
    takeback("undo a6")
    takeback("undo a4")
    takeback("undo Bb6")
    takeback("undo d4")
    takeback("undo d6")
    takeback("undo O-O")
    takeback("undo Qe7")
    takeback("undo c3")
    takeback("undo Bc5")
    takeback("undo Bc4  - back to after 2...Nc6")

    section("Insert variation: 3.Bb5 Nf6 4.O-O")
    move("f1b5",  "3. Bb5      (variation)")
    move("g8f6",  "3... Nf6")
    move("e1g1",  "4. O-O")

    section("Takeback variation, confirm mainline")
    takeback("undo O-O")
    takeback("undo Nf6")
    takeback("undo Bb5")

    move("f1c4",  "3. Bc4      (mainline confirmed)")

    print("\n" + "=" * 55)
    print("  All variations inserted!")
    print("=" * 55)
    print("""
Expected final PGN:
1.e4 e5 2.Nf3 Nc6 3.Bc4
( 3.Bb5 Nf6 4.O-O )
3...Bc5 4.c3 Qe7 5.O-O d6 6.d4 Bb6 7.a4 a6 8.a5 Ba7
( 8...Bxa5 9.d5 Nd8 10.Rxa5 )
( 8...Nxa5 9.Rxa5 Bxa5 10.Qa4+ b5 11.Bxb5+ axb5
  12.Qxb5+ Bd7 13.Qb7 Qd8 14.dxe5 )
9.h3 Nf6 10.dxe5 Nxe5 11.Nxe5 Qxe5 12.Nd2 Bxh3
( 12...Nxe4 13.Nxe4 Qxe4 14.Re1 )
13.gxh3 Qg3+ 14.Kh1 Qxh3+ 15.Kg1 Ng4
16.Nf3 ( 16.Re1 Bxf2# )
16...Qg3+ 17.Kh1 Bxf2
18.Rxf2 ( 18.Bxf7+ Kxf7 19.Qd5+ Ke7 20.Bg5+ Kd7 21.Qf5+ Kc6 )
18...Nxf2# *

Note: After phase 7 only 3.Bc4 is confirmed - 
navigate forward manually in Scid to see full mainline.
""")


if __name__ == "__main__":
    main()