# 🏭 Industrial IoT Telemetry System

An end-to-end telemetry pipeline that demonstrates edge-to-cloud integration:
a multithreaded **C++** sensor node generates simulated machine data, and an
asynchronous **Python (FastAPI)** edge gateway ingests, validates, and serves
that data over a REST API.

The goal of this project is to show a full slice of an industrial data
pipeline — from the device/edge layer up to a cloud-native backend — rather
than just a single-language demo.

```
┌────────────────────┐   MQTT publish (JSON)   ┌─────────┐   MQTT subscribe   ┌──────────────────────┐
│   C++ Sensor Node   │ ───────────────────────▶│ Broker  │───────────────────▶│  Python Edge Gateway │
│  (multithreaded,    │                          │(mosquitto)│                  │  (FastAPI, async,    │
│   OOP, Paho MQTT)    │                          └─────────┘                  │   Pydantic)           │
└────────────────────┘                                                        └──────────────────────┘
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
- **Networking** — payloads are serialized to JSON and published to an MQTT
  broker using **Paho MQTT C++** (`paho-mqttpp3`).
- Built with **CMake** and standard C++17.

### 2. Python Edge Gateway (`python-edge-gateway/`)
- **Asynchronous API** built with **FastAPI** and `uvicorn`.
- **MQTT subscriber** (`paho-mqtt`) consumes readings from the broker in the
  background and feeds them into the in-memory buffer.
- **Strict validation** of incoming telemetry using **Pydantic** models.
- In-memory ring buffer exposing the most recent readings via REST.
- A `POST /api/v1/telemetry` endpoint remains for manual/debug injection.
- **Containerized** with Docker.

## 🛠️ Tech Stack
- **Edge application:** C++17, CMake, Paho MQTT C++, `std::thread`
- **Gateway:** Python 3.12+, FastAPI, Uvicorn, Pydantic, paho-mqtt
- **Broker:** Eclipse Mosquitto
- **Infrastructure:** Docker, Docker Compose

## 🚀 Quick Start

```bash
git clone https://github.com/cakareda/industrial-iot-telemetry.git
cd industrial-iot-telemetry
```

### Option A — Run natively on Linux (Ubuntu / WSL2)
Tested on Ubuntu 26.04 under WSL2 with g++ 15, CMake 4.2 and Python 3.14.

**1. Install the dependencies:**
```bash
sudo apt update
sudo apt install -y g++ cmake gdb libssl-dev \
    mosquitto mosquitto-clients \
    libpaho-mqtt-dev libpaho-mqttpp-dev python3-venv
```
The `mosquitto` package installs the broker as a systemd service and starts it
on port 1883 (`systemctl status mosquitto`).

**2. Start the gateway** (terminal 1):
```bash
cd python-edge-gateway
python3 -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt
uvicorn main:app --port 8000
```

**3. Build and run the sensor node** (terminal 2):
```bash
cd cpp-sensor-node
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
MQTT_BROKER_URL=tcp://localhost:1883 ./build/sensor_node
```
Stop it with `Ctrl+C`: the node catches `SIGINT`/`SIGTERM` and shuts its
threads down cleanly.

**4. Watch the data flow** (terminal 3):
```bash
mosquitto_sub -t telemetry/readings -v            # raw MQTT messages
curl "localhost:8000/api/v1/telemetry?limit=5"    # what the gateway stored
```

### Option B — Docker Compose
```bash
docker compose up --build
```
This starts the Mosquitto broker, the gateway and the sensor node; the sensor
node waits until the gateway's health check passes, then starts publishing.

## 🔌 API Endpoints

| Method | Endpoint                | Description                                            |
|--------|--------------------------|---------------------------------------------------------|
| GET    | `/api/v1/telemetry`     | Returns the most recent readings, newest first (`?limit=1..500`, default 100) |
| GET    | `/health`                | Liveness/readiness check                                |
| POST   | `/api/v1/telemetry`     | Manual/debug injection of one reading (sensor nodes publish over MQTT) |

## ✅ Testing
```bash
cd python-edge-gateway
pytest
```
Tests cover the `/health` endpoint, telemetry ingestion and validation
(invalid sensor types are rejected with `422`), ordering and the `limit`
parameter.

## 🗺️ Roadmap
- [x] Replace raw HTTP with **MQTT** for a proper pub/sub, event-driven flow.
- [ ] Add a small **Qt** desktop dashboard that subscribes to live readings.
- [ ] Persist readings to PostgreSQL instead of an in-memory buffer.
- [ ] Add a GitHub Actions CI pipeline (build C++, lint + test Python).

## 📄 License
MIT