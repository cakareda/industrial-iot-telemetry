# 🏭 Industrial IoT Telemetry System

An end-to-end telemetry pipeline that demonstrates edge-to-cloud integration:
a multithreaded **C++** sensor node generates simulated machine data, and an
asynchronous **Python (FastAPI)** edge gateway ingests, validates, and serves
that data over a REST API.

The goal of this project is to show a full slice of an industrial data
pipeline — from the device/edge layer up to a cloud-native backend — rather
than just a single-language demo.

```
┌────────────────────┐        HTTP POST (JSON)        ┌──────────────────────┐
│   C++ Sensor Node   │ ──────────────────────────────▶│  Python Edge Gateway │
│  (multithreaded,    │                                 │  (FastAPI, async,    │
│   OOP, libcurl)      │                                │   Pydantic)           │
└────────────────────┘                                 └──────────────────────┘
                                                                   │
                                                                   ▼
                                                        GET /api/v1/telemetry
                                                        GET /health
```

## 🏗️ Architecture & Features

### 1. C++ Sensor Node (`cpp-sensor-node/`)
- **Object-oriented design** — a `Sensor` class models each simulated device
  (temperature/pressure), with its own random number generator so it can run
  safely on its own thread.
- **Multithreading** — one `std::thread` per sensor, simulating several
  independent machines reporting concurrently.
- **Networking** — payloads are serialized to JSON and sent over HTTP using
  `libcurl`.
- Built with **CMake** and standard C++17.

### 2. Python Edge Gateway (`python-edge-gateway/`)
- **Asynchronous API** built with **FastAPI** and `uvicorn`.
- **Strict validation** of incoming telemetry using **Pydantic** models.
- In-memory ring buffer exposing the most recent readings via REST.
- **Containerized** with Docker.

## 🛠️ Tech Stack
- **Edge application:** C++17, CMake, libcurl, `std::thread`
- **Gateway:** Python 3.12, FastAPI, Uvicorn, Pydantic
- **Infrastructure:** Docker, Docker Compose

## 🚀 Quick Start

### Option A — Docker Compose (recommended)
```bash
git clone https://github.com/<your-username>/industrial-iot-telemetry.git
cd industrial-iot-telemetry
docker-compose up --build
```
This builds and runs both services; the C++ node will start posting
simulated readings to the gateway automatically.

### Option B — Run locally

**Gateway:**
```bash
cd python-edge-gateway
python -m venv .venv
source .venv/bin/activate   # Windows: .venv\Scripts\activate
pip install -r requirements.txt
uvicorn main:app --reload
```

**Sensor node** (requires CMake and libcurl dev headers):
```bash
cd cpp-sensor-node
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
GATEWAY_URL=http://localhost:8000/api/v1/telemetry ./build/sensor_node
```

## 🔌 API Endpoints

| Method | Endpoint                | Description                              |
|--------|--------------------------|-------------------------------------------|
| POST   | `/api/v1/telemetry`     | Ingests one telemetry reading from a node |
| GET    | `/api/v1/telemetry`     | Returns the most recent readings          |
| GET    | `/health`                | Liveness/readiness check                  |

## ✅ Testing
```bash
cd python-edge-gateway
pytest
```
Basic tests cover the `/health` endpoint and telemetry ingestion/validation.

## 🗺️ Roadmap
- [ ] Replace raw HTTP with **MQTT** (e.g. Paho MQTT C++ / `asyncio-mqtt`)
      for a proper pub/sub, event-driven flow.
- [ ] Add a small **Qt** desktop dashboard that subscribes to live readings.
- [ ] Persist readings to PostgreSQL instead of an in-memory buffer.
- [ ] Add a GitHub Actions CI pipeline (build C++, lint + test Python).

## 📄 License
MIT