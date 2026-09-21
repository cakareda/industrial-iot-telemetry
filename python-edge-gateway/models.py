from enum import Enum

from pydantic import BaseModel, Field


class SensorType(str, Enum):
    temperature = "temperature"
    pressure = "pressure"


class TelemetryReading(BaseModel):
    sensor_id: str = Field(min_length=1)
    sensor_type: SensorType
    value: float
    timestamp_ms: int = Field(gt=0)


class HealthStatus(BaseModel):
    status: str = "ok"
