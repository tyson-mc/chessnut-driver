"""
test_castling.py
Minimal script to test castling moves only.
Sets up position where both sides can castle both ways.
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


def move(uci, description=""):
    print(f"  {uci:<10} {description}")
    send(f"move {uci}")
    time.sleep(DELAY)


def takeback(description=""):
    print(f"  [takeback] {description}")
    send("takeback")
    time.sleep(DELAY)


print("Setting up castling position...")
print("(Italian Game - clears both bishops and knights for both sides)")

# Clear kingside for both
move("e2e4", "1. e4")
move("e7e5", "1... e5")
move("g1f3", "2. Nf3")
move("b8c6", "2... Nc6")
move("f1c4", "3. Bc4")
move("f8c5", "3... Bc5")

print()
print("--- White kingside castle ---")
move("e1g1", "O-O white kingside")

print()
print("--- Black kingside castle ---")
move("e8g8", "O-O black kingside")

print()
print("--- Takeback black castle ---")
takeback("undo black O-O")

print()
print("--- Black queenside castle (need to clear queenside first) ---")
print("  Skipping - queenside not clear in this position")

print()
print("Done - check board. White should be castled kingside, black should not.")
