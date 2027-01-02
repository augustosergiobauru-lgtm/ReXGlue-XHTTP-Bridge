"""Optional durable storage for the original loopback session lab.

Lab tokens remain process-local; only session IDs, lab subjects and expiry are
persisted. No title identity, protocol, credentials or network routes.
"""
from contextlib import closing
from pathlib import Path
import math
import os
import secrets
import sqlite3
import time
from session_server import Sessions


class SQLiteSessions(Sessions):
    def __init__(self, path, ttl=30.0, clock=time.time):
        if not math.isfinite(ttl) or not 0 < ttl <= 3600:
            raise ValueError("invalid lab session TTL")
        super().__init__(ttl)
        self.path = Path(path)
        self.clock = clock
        # A local lab database must reside in the caller's private directory.
        # Do not change permissions of a preexisting file or follow symlinks.
        if self.path.is_symlink():
            raise ValueError("database symlink is not allowed")
        try:
            fd = os.open(self.path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        except FileExistsError:
            if not self.path.is_file() or self.path.is_symlink():
                raise ValueError("database must be a regular file")
            if os.name == "posix" and self.path.stat().st_mode & 0o077:
                raise ValueError("database must have private permissions")
        else:
            os.close(fd)
        with closing(self.connect()) as db, db:
            db.execute("CREATE TABLE IF NOT EXISTS lab_session ("
                       "id TEXT PRIMARY KEY, subject TEXT NOT NULL, expires REAL NOT NULL)")
            db.execute("CREATE INDEX IF NOT EXISTS lab_session_expiry ON lab_session(expires)")

    def connect(self):
        return sqlite3.connect(self.path, timeout=5.0)

    def prune(self, db, now):
        db.execute("DELETE FROM lab_session WHERE expires <= ?", (now,))

    def create(self, principal):
        if not principal[1]:
            return 403, b"forbidden"
        # The DB transaction serializes cap check + insert across processes.
        with closing(self.connect()) as db, db:
            db.execute("BEGIN IMMEDIATE")
            now = self.clock()
            self.prune(db, now)
            if db.execute("SELECT COUNT(*) FROM lab_session").fetchone()[0] >= 64:
                return 429, b"capacity"
            key = secrets.token_hex(16)
            db.execute("INSERT INTO lab_session VALUES (?, ?, ?)",
                       (key, principal[0], now + self.ttl))
            return 201, key.encode("ascii")

    def access(self, principal, key, delete=False):
        if delete and not principal[1]:
            return 403, b"forbidden"
        with closing(self.connect()) as db, db:
            db.execute("BEGIN IMMEDIATE")
            self.prune(db, self.clock())
            entry = db.execute("SELECT subject FROM lab_session WHERE id = ?", (key,)).fetchone()
            if entry is None or entry[0] != principal[0]:
                return 404, b"not found"
            if delete:
                db.execute("DELETE FROM lab_session WHERE id = ?", (key,))
                return 204, b""
            return 200, b"active"
