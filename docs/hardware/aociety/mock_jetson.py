#!/usr/bin/env python3
"""Aociety PC 侧本地事件模拟器。只监听 127.0.0.1，无传感器、云端或模型调用。

用法  python mock_jetson.py [--port 18765]
测试中使用虚构值。向真实 PC 服务调用 care 接口可能产生模型费用。
"""
import argparse
import json
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit


class Feed:
    def __init__(self):
        self.lock = threading.Lock()
        self.last_ms = 0
        self.events = []
        self.broken = False

    def change(self, command):
        with self.lock:
            if command == "empty":
                self.events.clear()
                self.broken = False
                return "Empty feed. Existing PC pending state is not reset."
            if command == "bad":
                self.broken = True
                return "Malformed feed. Use empty to recover."
            if command == "repeat":
                return "The same event IDs and timestamps will be returned."
            if command not in ("risk", "quiet", "care", "pair"):
                return "Unknown command. Try risk, quiet, care, repeat, pair, empty, bad, quit."
            self.broken = False
            for cmd in (["care", "care"] if command == "pair" else [command]):
                self.last_ms = max(time.time_ns() // 1_000_000, self.last_ms + 1)
                if cmd == "risk":
                    kind, payload = "RiskUpdate", {"A": 0.2}
                else:
                    kind = "CarePlanReady"
                    payload = {"care_plan": {"decision": "CARE" if cmd == "care" else "SKIP"}}
                self.events.insert(0, {"type": kind, "timestamp_ms": self.last_ms, "payload": payload})
            del self.events[50:]
            return json.dumps(self.events[:2 if command == "pair" else 1], ensure_ascii=True)

    def snapshot(self, limit):
        with self.lock:
            return {"events": "broken" if self.broken else self.events[:limit]}


def make_server(port):
    feed = Feed()

    class Handler(BaseHTTPRequestHandler):
        def reply(self, status, data):
            body = json.dumps(data, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
            self.send_response(status)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            url = urlsplit(self.path)
            if url.path != "/events":
                return self.reply(404, {"error": "not_found"})
            try:
                limit = int(parse_qs(url.query, keep_blank_values=True).get("limit", ["50"])[0])
                if not 1 <= limit <= 50:
                    raise ValueError
            except ValueError:
                return self.reply(400, {"error": "limit must be 1..50"})
            self.reply(200, feed.snapshot(limit))

        def log_message(self, *args):
            pass

    return ThreadingHTTPServer(("127.0.0.1", port), Handler), feed


def main():
    parser = argparse.ArgumentParser(description="Aociety loopback mock /events feed")
    parser.add_argument("--port", type=int, default=18765)
    args = parser.parse_args()
    if not 1 <= args.port <= 65535:
        parser.error("Port must be 1..65535")
    server, feed = make_server(args.port)
    worker = threading.Thread(target=server.serve_forever, daemon=True)
    worker.start()
    print(f"GET http://127.0.0.1:{server.server_port}/events?limit=50")
    print("Start empty. Commands: risk, quiet, care, repeat, pair, empty, bad, quit.")
    print("A real PC care request can call a paid model. Use quiet for a no-model test.")
    try:
        while True:
            cmd = input("mock> ").strip().lower()
            if cmd == "quit":
                break
            print(feed.change(cmd))
    except (EOFError, KeyboardInterrupt):
        pass
    finally:
        server.shutdown()
        server.server_close()
        worker.join()


if __name__ == "__main__":
    main()
