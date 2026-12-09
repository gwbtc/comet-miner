#!/usr/bin/env python3
"""Local web UI for mining vanity nyms.

Serves a single-page UI and drives the comet_miner binary as a
subprocess, relaying its results as JSON.  Stdlib only.

Usage:
  python3 ui/serve.py [--miner PATH] [--port PORT]

Without --miner, the first comet_miner binary under zig-out/ is used.
"""

import argparse
import json
import re
import subprocess
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
UI_DIR = Path(__file__).resolve().parent

STAR_RE = re.compile(r"^[a-z]{6}$")
SPEC_RE = re.compile(r"^[!-~]{1,256}$")  # printable ASCII, no spaces needed

RESULT_KEYS = ("seed", "ring", "feed", "mnemonym", "comet")


def find_miner():
    paths = [p for p in REPO.glob("zig-out/*/comet_miner") if p.is_file()]
    return max(paths, key=lambda p: p.stat().st_mtime) if paths else None


def word_aq(word):
    return sum(
        ord(c) - ord("0") if c.isdigit() else ord(c) - ord("a") + 10
        for c in word
        if c.isalnum()
    )


class Job:
    """The single mining subprocess and everything parsed from it."""

    def __init__(self):
        self.lock = threading.Lock()
        self.proc = None
        self.status = "idle"  # idle | mining | done | stopped | error
        self.cmd = []
        self.tries = 0
        self.started = None
        self.results = []
        self.stderr = []

    def snapshot(self):
        with self.lock:
            elapsed = time.time() - self.started if self.started else 0
            return {
                "status": self.status,
                "cmd": self.cmd,
                "tries": self.tries,
                "elapsed": round(elapsed, 1),
                "rate": round(self.tries / elapsed) if elapsed > 1 else None,
                "results": list(self.results),
                "stderr": self.stderr[-20:],
            }

    def start(self, cmd):
        with self.lock:
            if self.proc is not None and self.proc.poll() is None:
                return False
            self.proc = subprocess.Popen(
                cmd,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True,
                cwd=REPO,
            )
            self.status = "mining"
            self.cmd = cmd
            self.tries = 0
            self.started = time.time()
            self.results = []
            self.stderr = []
        threading.Thread(target=self._read_stdout, daemon=True).start()
        threading.Thread(target=self._read_stderr, daemon=True).start()
        threading.Thread(target=self._reap, daemon=True).start()
        return True

    def stop(self):
        with self.lock:
            proc = self.proc
        if proc is not None and proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=3)
            except subprocess.TimeoutExpired:
                proc.kill()
            with self.lock:
                self.status = "stopped"

    def _read_stdout(self):
        proc = self.proc
        block = {}
        for line in proc.stdout:
            key, sep, value = line.partition(":")
            if not sep:
                continue
            key, value = key.strip(), value.strip()
            if key == "tries":
                with self.lock:
                    self.tries = int(value)
            elif key in RESULT_KEYS:
                block[key] = value
                if key == "comet":
                    block["tries"] = self.tries
                    with self.lock:
                        self.results.append(block)
                    block = {}

    def _read_stderr(self):
        proc = self.proc
        for line in proc.stderr:
            line = line.strip()
            if line:
                with self.lock:
                    self.stderr.append(line)

    def _reap(self):
        proc = self.proc
        code = proc.wait()
        with self.lock:
            if self.status == "mining":
                self.status = "done" if code == 0 else "error"


JOB = Job()
MINER = None


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def _json(self, obj, code=200):
        body = json.dumps(obj).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path in ("/", "/index.html"):
            body = (UI_DIR / "index.html").read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
        elif self.path == "/meta":
            words = (REPO / "wordlists" / "english.txt").read_text().split()
            rhyme = json.loads((UI_DIR / "rhyme-classes.json").read_text())
            self._json(
                {
                    "words": words,
                    "aq": [word_aq(w) for w in words],
                    "rhyme": rhyme["classes"],
                    "defaultStar": "daplyd",
                    "miner": str(MINER) if MINER else None,
                }
            )
        elif self.path == "/status":
            self._json(JOB.snapshot())
        else:
            self._json({"error": "not found"}, 404)

    def do_POST(self):
        length = int(self.headers.get("Content-Length", 0))
        try:
            req = json.loads(self.rfile.read(length) or b"{}")
        except json.JSONDecodeError:
            return self._json({"error": "bad json"}, 400)

        if self.path == "/stop":
            JOB.stop()
            return self._json({"ok": True})
        if self.path != "/start":
            return self._json({"error": "not found"}, 404)

        if MINER is None:
            return self._json(
                {"error": "no comet_miner binary found; build it first"}, 500
            )

        cmd = [str(MINER), "-c", "-m"]
        stars = req.get("stars") or []
        if req.get("anyStar"):
            cmd.append("-a")
        elif not stars:
            return self._json({"error": "give at least one star"}, 400)
        for star in stars if not req.get("anyStar") else []:
            if not STAR_RE.match(star):
                return self._json({"error": f"bad star name: {star!r}"}, 400)
        nym_words = req.get("nymWords")
        if nym_words is not None:
            if not isinstance(nym_words, int) or not 1 <= nym_words <= 12:
                return self._json({"error": "nymWords must be 1-12"}, 400)
            cmd += ["-n", str(nym_words)]
        tweak = req.get("tweak")
        if tweak:
            # A Hoon atom expression, e.g. 0x6cc1.62e0.34dc or 'foobar';
            # passed as a single argv entry, never through a shell.
            if (
                not isinstance(tweak, str)
                or len(tweak) > 4000
                or any(ord(c) < 32 for c in tweak)
            ):
                return self._json({"error": "bad tweak"}, 400)
            cmd += ["-t", tweak]
        if req.get("keepMining"):
            cmd.append("-k")
        for spec in req.get("vanity") or []:
            if not isinstance(spec, str) or not SPEC_RE.match(spec):
                return self._json({"error": f"bad vanity spec: {spec!r}"}, 400)
            cmd += ["-V", spec]
        if not req.get("anyStar"):
            cmd += stars

        if not JOB.start(cmd):
            return self._json({"error": "already mining; stop first"}, 409)
        return self._json({"ok": True, "cmd": cmd})


def main():
    global MINER
    ap = argparse.ArgumentParser()
    ap.add_argument("--miner", type=Path, default=None)
    ap.add_argument("--port", type=int, default=8177)
    args = ap.parse_args()
    MINER = args.miner or find_miner()
    if MINER is None:
        print("warning: no comet_miner binary under zig-out/; build first")
    server = ThreadingHTTPServer(("127.0.0.1", args.port), Handler)
    print(f"vanity nym miner UI: http://127.0.0.1:{args.port}/")
    print(f"miner: {MINER}")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        JOB.stop()


if __name__ == "__main__":
    main()
