"""
test_castle_takeback.py
Tests takeback specifically after castling - test 4 only.
Variation then takeback back through castle.
"""

import socket
import time
import sys

HOST = 'localhost'
PORT = 9999
DELAY = 3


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


def move(san, description=""):
    label = f"  {san:<10} {description}" if description else f"  {san}"
    print(label)
    send(f"move {san}")
    time.sleep(DELAY)


def takeback(description=""):
    label = f"  [takeback] {description}" if description else "  [takeback]"
    print(label)
    send("takeback")
    time.sleep(DELAY)


def main():
    print("=" * 50)
    print("  Test 4: Variation then takeback through castle")
    print("=" * 50)
    time.sleep(1)

    print("\n  Setup position...")
    move("e2e4", "1. e4")
    move("e7e5", "1... e5")
    move("g1f3", "2. Nf3")
    move("b8c6", "2... Nc6")
    move("f1c4", "3. Bc4")
    move("f8c5", "3... Bc5")
    move("d2d3", "4. d3")
    move("g8f6", "4... Nf6")
    move("b1c3", "5. Nc3")
    move("e8g8", "5... O-O (black castles)")

    print("\n  Now entering white queenside castle as variation...")
    move("e1c1", "5... O-O-O (variation - queenside)")

    print("\n  Taking back through queenside castle...")
    takeback("undo O-O-O")

    print("\n  Playing mainline kingside castle...")
    move("e1g1", "5... O-O (mainline)")

    print("\n" + "=" * 50)
    print("  Test complete - check PGN window")
    print("=" * 50)
    print("""
Expected: 
  5... O-O with variation ( 5... O-O-O )
  Black king on g8, rook on f8
""")


if __name__ == "__main__":
    main()
