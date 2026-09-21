from fastapi import FastAPI, Query, status

from models import HealthStatus, TelemetryReading
from storage import TelemetryBuffer

app = FastAPI(title="Industrial IoT Edge Gateway")
buffer = TelemetryBuffer()


@app.get("/health", response_model=HealthStatus)
async def health() -> HealthStatus:
    return HealthStatus()


@app.post(
    "/api/v1/telemetry",
    response_model=TelemetryReading,
    status_code=status.HTTP_201_CREATED,
)
async def ingest_telemetry(reading: TelemetryReading) -> TelemetryReading:
    buffer.add(reading)
    return reading


@app.get("/api/v1/telemetry", response_model=list[TelemetryReading])
async def get_telemetry(limit: int = Query(default=100, ge=1, le=500)) -> list[TelemetryReading]:
    return buffer.latest(limit)
