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
- **Hardware abstraction layer** (`src/hal/`) — sensors talk to hardware only
  through the `ISensorDriver` interface (pure virtual class). The current
  `SimulatedSensorDriver` models a real sensor chip:
  - an 8-bit `volatile` **status register** (`READY`, `DATA_READY`, `ERROR`
    bits) handled with set/clear/toggle/test bit helpers (`Register.h`);
  - a **12-bit ADC** whose raw value is stored in two **big-endian** data
    registers and scaled to physical units;
  - optional fault injection (`SENSOR_FAULT_RATE=0.2`) to exercise error handling.
- **Dependency injection** — `Sensor` receives its driver as a
  `std::unique_ptr<ISensorDriver>` (single owner, freed automatically: RAII),
  so a real I2C/SPI driver can replace the simulated one without touching
  `Sensor`, and tests can use a fake driver.
- **Multithreading** — one `std::thread` per sensor, simulating several
  independent machines reporting concurrently; a `std::atomic<bool>` set by
  the `SIGINT`/`SIGTERM` handler stops them cleanly.
- **Networking** — payloads are serialized to JSON and published to an MQTT
  broker using **Paho MQTT C++** (`paho-mqttpp3`), QoS 1.
- **Unit tests** (`tests/test_hal.cpp`, run with `ctest`) for the bit helpers,
  byte order, the simulated driver and `Sensor` with a fake driver.
- Built with **CMake** and standard C++17, with `-Wall -Wextra -Wpedantic`.

> The data is simulated: no physical sensor is connected yet. The HAL is the
> point where a real driver (e.g. I2C via `/dev/i2c-1`) would plug in.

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
**C++ (HAL and Sensor):**
```bash
cd cpp-sensor-node
cmake -B build && cmake --build build
ctest --test-dir build --output-on-failure
```

**Python (gateway):**
```bash
cd python-edge-gateway
pytest
```
Tests cover the `/health` endpoint, telemetry ingestion and validation
(invalid sensor types are rejected with `422`), ordering and the `limit`
parameter.

## 🧰 Helper scripts (`scripts/`)
| Script | What it does | Exit code |
|---|---|---|
| `run_local.sh` | Checks/starts the broker, sets up the venv, builds the C++ node, starts gateway + node; `Ctrl+C` stops both cleanly | non-zero on failure |
| `health_check.sh` | Checks broker, gateway `/health` and that telemetry is arriving | `0` healthy, `1` failed |
| `analyze_logs.sh` | Counts problem lines in `logs/*.log` and lists the most frequent ones | `0` no errors, `1` errors |

## 📦 Deployment with systemd (`deploy/`)
On a Linux device the two services are managed by **systemd**, the same way
the Mosquitto broker is:

```bash
sudo ./deploy/install.sh                  # install / update and start
systemctl status iot-gateway iot-sensor-node
journalctl -u iot-sensor-node -f          # follow the logs
sudo ./deploy/install.sh --uninstall      # remove everything
```

- Programs are installed to `/opt/iot-telemetry` and run as a dedicated
  system user `iot-telemetry` (no login, no home, not root).
- **Restart policy:** the sensor node uses `Restart=always`, the gateway
  `Restart=on-failure`; both come back 2 s after a crash.
- **Clean stop:** `systemctl stop` sends `SIGTERM`; the C++ node catches it and
  stops its threads before exiting.
- **Configuration** is passed with `Environment=` (the same variables Docker
  Compose uses), so the code is identical in every environment.

### Why isolate services?
Each service only gets what it needs, so a bug or a compromise in one of them
cannot damage the others or the device:

| Mechanism | systemd unit (`deploy/*.service`) | Docker Compose |
|---|---|---|
| Unprivileged user | `User=iot-telemetry`, `NoNewPrivileges=yes` | `USER` in the Dockerfile (not set yet in this repo's images) |
| File system | `ProtectSystem=strict`, `ProtectHome=yes`, `PrivateTmp=yes` | separate container file system |
| Hardware access | `PrivateDevices=yes` (a real driver would get only its device, e.g. `/dev/i2c-1`) | `devices:` must be granted explicitly |
| Resources | `MemoryMax=64M`, `CPUQuota=25%` | `mem_limit`, `cpus` |
| Restart | `Restart=always` | `restart: always` |

Both use the same Linux kernel features (cgroups and namespaces).
systemd is lighter and is what usually runs on an embedded Linux image;
containers add their own file system and dependencies, which makes updates
reproducible and keeps services from conflicting with each other.

## 🗺️ Roadmap
- [x] Replace raw HTTP with **MQTT** for a proper pub/sub, event-driven flow.
- [ ] Add a small **Qt** desktop dashboard that subscribes to live readings.
- [ ] Persist readings to PostgreSQL instead of an in-memory buffer.
- [ ] Add a GitHub Actions CI pipeline (build C++, lint + test Python).

## 📄 License
MIT