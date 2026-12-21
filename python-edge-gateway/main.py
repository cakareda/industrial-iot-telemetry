import logging

from fastapi import FastAPI, Query, status

import mqtt_consumer
from models import HealthStatus, TelemetryReading
from storage import TelemetryBuffer

# One line per log record, with time and level, so logs are easy to grep.
logging.basicConfig(
    level=logging.INFO,
    format="%(asctime)s %(levelname)s %(name)s: %(message)s",
)

app = FastAPI(title="Industrial IoT Edge Gateway")
buffer = TelemetryBuffer()


@app.on_event("startup")
async def on_startup() -> None:
    app.state.mqtt_client = mqtt_consumer.start(buffer)


@app.on_event("shutdown")
async def on_shutdown() -> None:
    client = getattr(app.state, "mqtt_client", None)
    if client is not None:
        client.loop_stop()
        client.disconnect()


@app.get("/health", response_model=HealthStatus)
async def health() -> HealthStatus:
    return HealthStatus()


@app.post(
    "/api/v1/telemetry",
    response_model=TelemetryReading,
    status_code=status.HTTP_201_CREATED,
)
async def ingest_telemetry(reading: TelemetryReading) -> TelemetryReading:
    """Manual/debug ingestion endpoint; sensor nodes publish over MQTT."""
    buffer.add(reading)
    return reading


@app.get("/api/v1/telemetry", response_model=list[TelemetryReading])
async def get_telemetry(limit: int = Query(default=100, ge=1, le=500)) -> list[TelemetryReading]:
    return buffer.latest(limit)
