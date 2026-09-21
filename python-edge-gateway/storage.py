from collections import deque
from threading import Lock

from models import TelemetryReading


class TelemetryBuffer:
    """Thread-safe in-memory ring buffer of the most recent readings."""

    def __init__(self, max_size: int = 500) -> None:
        self._buffer: deque[TelemetryReading] = deque(maxlen=max_size)
        self._lock = Lock()

    def add(self, reading: TelemetryReading) -> None:
        with self._lock:
            self._buffer.append(reading)

    def latest(self, limit: int = 100) -> list[TelemetryReading]:
        with self._lock:
            items = list(self._buffer)[-limit:]
        return list(reversed(items))
