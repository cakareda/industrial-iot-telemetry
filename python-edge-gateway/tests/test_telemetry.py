from fastapi.testclient import TestClient

from main import app, buffer

client = TestClient(app)


def setup_function() -> None:
    buffer._buffer.clear()


def test_health() -> None:
    response = client.get("/health")
    assert response.status_code == 200
    assert response.json() == {"status": "ok"}


def test_ingest_telemetry() -> None:
    payload = {
        "sensor_id": "temp-01",
        "sensor_type": "temperature",
        "value": 42.5,
        "timestamp_ms": 1700000000000,
    }
    response = client.post("/api/v1/telemetry", json=payload)
    assert response.status_code == 201
    assert response.json() == payload


def test_ingest_telemetry_rejects_invalid_type() -> None:
    payload = {
        "sensor_id": "temp-01",
        "sensor_type": "humidity",
        "value": 42.5,
        "timestamp_ms": 1700000000000,
    }
    response = client.post("/api/v1/telemetry", json=payload)
    assert response.status_code == 422


def test_get_telemetry_returns_latest_first() -> None:
    for i in range(3):
        client.post(
            "/api/v1/telemetry",
            json={
                "sensor_id": f"pressure-{i}",
                "sensor_type": "pressure",
                "value": i,
                "timestamp_ms": 1700000000000 + i,
            },
        )

    response = client.get("/api/v1/telemetry")
    assert response.status_code == 200
    readings = response.json()
    assert len(readings) == 3
    assert readings[0]["sensor_id"] == "pressure-2"


def test_get_telemetry_respects_limit() -> None:
    for i in range(5):
        client.post(
            "/api/v1/telemetry",
            json={
                "sensor_id": f"temp-{i}",
                "sensor_type": "temperature",
                "value": i,
                "timestamp_ms": 1700000000000 + i,
            },
        )

    response = client.get("/api/v1/telemetry", params={"limit": 2})
    assert response.status_code == 200
    assert len(response.json()) == 2
