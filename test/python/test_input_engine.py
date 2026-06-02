"""
test_input_engine.py
Tests moves, variations, takebacks, and castling via fake_board control server.
"""

import socket
import time
import sys

HOST = 'localhost'
PORT = 9999
DELAY = 2


def send(msg):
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
        sys.exit(1)


def move(uci, description=""):
    label = f"  {uci:<10} {description}" if description else f"  {uci}"
    print(label)
    send(f"move {uci}")
    time.sleep(DELAY)


def takeback(description=""):
    label = f"  [takeback] {description}" if description else "  [takeback]"
    print(label)
    send("takeback")
    time.sleep(DELAY)


def section(title):
    print()
    print("=" * 50)
    print(f"  {title}")
    print("=" * 50)


# ----------------------------------------------------------------
# Test 1: Basic moves
# ----------------------------------------------------------------
section("Test 1: Basic moves")
move("e2e4", "1. e4")
move("e7e5", "1... e5")
move("d2d4", "2. d4")
move("d7d5", "2... d5")
print("  Expected: 4 moves in mainline, e4 d4 vs e5 d5")

time.sleep(2)

# ----------------------------------------------------------------
# Test 2: Takeback
# ----------------------------------------------------------------
section("Test 2: Takeback")
takeback("undo 2... d5")
takeback("undo 2. d4")
print("  Expected: back to after 1... e5, only e4 e5 in mainline")

time.sleep(2)

# ----------------------------------------------------------------
# Test 3: Variation
# ----------------------------------------------------------------
section("Test 3: Variation after takeback")
move("g1f3", "2. Nf3 (instead of d4)")
move("b8c6", "2... Nc6")
move("f1c4", "3. Bc4")
move("f8c5", "3... Bc5")
print("  Expected: mainline now e4 e5 Nf3 Nc6 Bc4 Bc5")

time.sleep(2)

# ----------------------------------------------------------------
# Test 4: Castling
# ----------------------------------------------------------------
section("Test 4: Castling")
move("e1g1", "white kingside castle O-O")
move("e8g8", "black kingside castle O-O")
print("  Expected: both kings castled kingside")

time.sleep(2)

# ----------------------------------------------------------------
# Test 5: Variation with takeback through castling
# ----------------------------------------------------------------
section("Test 5: Variation + takeback through castling")
move("d2d3",  "7. d3")
move("d7d6",  "7... d6")

print("\n  Entering variation - black plays d5 instead...")
move("d6d5",  "7... d5 (variation)")
takeback("undo d5")
move("d6d6",  "7... d6 (back to mainline)")  # re-enter correct move
print("  Expected: mainline has d3 d6, variation has (d5)")

time.sleep(2)

# ----------------------------------------------------------------
# Test 6: Queenside castling
# ----------------------------------------------------------------
section("Test 6: Queenside castling")
# Need to clear path for queenside - just test the UCI encoding
move("d1d2",  "8. Qd2 (prep queenside)")
move("d8d7",  "8... Qd7")
print("  Note: full queenside castle needs pieces cleared - checking move encoding only")

print()
print("=" * 50)
print("  All tests sent - check PGN window and board")
print("=" * 50)
