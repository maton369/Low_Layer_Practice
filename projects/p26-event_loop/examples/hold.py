#!/usr/bin/env python3
"""1 万の接続を張って、そのまま持つ（run_observe.sh がサーバーのメモリとスレッドを見る間）。使い方: hold.py <port> <秒>"""
import socket
import sys
import time

port, seconds = int(sys.argv[1]), float(sys.argv[2])
socks = [socket.create_connection(("127.0.0.1", port)) for _ in range(10000)]
print("holding", len(socks), flush=True)
time.sleep(seconds)
