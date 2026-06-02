import sys
import time
import threading
import socket

def read_from_scid():
    for line in sys.stdin:
        line = line.strip()
        if not line:
            continue
        sys.stderr.write(f"SCID->: {line}\n")
        sys.stderr.flush()
        if line == "xboard":
            print("info Engine mode    : xboard", flush=True)
        elif line == "getposition":
            print("info FEN rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", flush=True)
        elif line == "getclock":
            pass
        elif line == "sysinfo":
            print("info string Fake Board Driver v1.0", flush=True)
        elif line == "quit":
            sys.exit(0)

def control_server():
    """Listen on localhost:9999 for manual commands."""
    server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    server.bind(('localhost', 9999))
    server.listen(1)
    sys.stderr.write("Control server listening on localhost:9999\n")
    sys.stderr.flush()
    while True:
        conn, _ = server.accept()
        with conn:
            for line in conn.makefile():
                line = line.strip()
                if not line:
                    continue
                sys.stderr.write(f"MANUAL->: {line}\n")
                sys.stderr.flush()
                print(line, flush=True)

# Send init
print("info string Chessboard found and initialised boobs", flush=True)

# Start both threads
threading.Thread(target=read_from_scid, daemon=True).start()
threading.Thread(target=control_server, daemon=True).start()

# Keep main thread alive
while True:
    time.sleep(1)