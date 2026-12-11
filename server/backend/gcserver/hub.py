"""Fan-out of live updates to WebSocket clients. Each client has a bounded queue; a client that cannot keep up
is dropped (it reconnects and reloads its state over REST)."""
from __future__ import annotations

import asyncio
import json
from typing import Any


class Hub:
    QUEUE = 256

    def __init__(self) -> None:
        self._clients: set[asyncio.Queue[str | None]] = set()
        self.loop: asyncio.AbstractEventLoop | None = None

    def subscribe(self) -> asyncio.Queue[str | None]:
        q: asyncio.Queue[str | None] = asyncio.Queue(self.QUEUE)
        self._clients.add(q)
        return q

    def unsubscribe(self, q: asyncio.Queue[str | None]) -> None:
        self._clients.discard(q)

    @property
    def clients(self) -> int:
        return len(self._clients)

    def publish(self, kind: str, data: Any) -> None:
        msg = json.dumps({"type": kind, "data": data}, separators=(",", ":"), default=str)
        try:
            running = asyncio.get_running_loop()
        except RuntimeError:
            running = None
        if self.loop is not None and running is not self.loop:
            # asyncio queues are not thread-safe: hand over to the event loop thread.
            self.loop.call_soon_threadsafe(self._fanout, msg)
            return
        self._fanout(msg)

    def _fanout(self, msg: str) -> None:
        for q in list(self._clients):
            try:
                q.put_nowait(msg)
            except asyncio.QueueFull:
                self._clients.discard(q)
                try:
                    q.put_nowait(None)  # tells the sender loop to close
                except asyncio.QueueFull:
                    pass
