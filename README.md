# Industrial IoT Telemetry

A small telemetry pipeline I built to practise the whole path from a device to a backend. A C++ sensor node reads (simulated) machine sensors and publishes the readings over MQTT. A Python gateway subscribes, validates each message and serves the latest readings over a REST API. On Linux both run as systemd services.

One thing up front: there is no real hardware here. The sensors are simulated, but the simulation is shaped like a real chip, with registers, status bits and an ADC, so that a real driver could replace it later without changing the rest of the code.

## Architecture

```
  C++ sensor node (one process, one thread per sensor)
 ┌──────────────────────────────────────────────────────┐
 │  SimulatedSensorDriver   status register + 12-bit ADC │
 │          │  ISensorDriver (HAL interface)             │
 │          ▼                                            │
 │       Sensor  ──▶  AdaptiveSampler  ──▶  NetworkClient │
 │                    publish or skip?      reconnects   │
 │                    how long to sleep?    with backoff │
 └───────────────────────────────────────────┬──────────┘
                                             │ MQTT, QoS 1, JSON
                                             │ topic telemetry/readings
                                             ▼
                                   ┌──────────────────┐
                                   │ Mosquitto broker │
                                   └────────┬─────────┘
                                            │ subscribe
                                            ▼
                         ┌────────────────────────────────────┐
                         │ Python gateway (FastAPI)           │
                         │ Pydantic validation → ring buffer  │
                         └────────────────┬───────────────────┘
                                          ▼
                              GET /api/v1/telemetry, GET /health
```

On a device, systemd starts and supervises the sensor node and the gateway (see [Deployment](#deployment-with-systemd)). Mosquitto runs as its own systemd service.

## Why this design?

I had to make a few choices along the way. These are the ones I'd want to explain to someone reviewing the code.

**MQTT instead of HTTP.** The first version of the node POSTed every reading to the gateway. That meant the device had to know the gateway's address, and every message paid for a full HTTP request. With MQTT the node only knows the broker and a topic. It doesn't care who is listening, so I can add a second consumer (a dashboard, a database writer) without touching the device. MQTT is also built for unreliable links, which is what sensors usually have.

**QoS 1.** QoS 0 can lose messages silently. QoS 2 guarantees exactly-once delivery but needs four packets per message. For telemetry, a rare duplicate is harmless while a lost reading is not, so QoS 1 (at least once) felt like the right middle ground.

**A hardware abstraction layer.** `Sensor` never touches hardware directly. It gets an `ISensorDriver` through its constructor (dependency injection). That gave me two things: unit tests can pass in a fake driver, and an I2C or SPI driver could replace the simulated one later. The simulated driver uses a `volatile` status register and two big-endian data registers on purpose, because that is what reading a real sensor chip looks like.

**C++ on the device, Python on the gateway.** The device side has to be small and predictable: the sensor node uses about 3 MB of RAM when it runs as a service. The gateway's job is parsing, validation and an HTTP API, and FastAPI with Pydantic does that in very little code. I'd rather use each language where it's strong than force one everywhere.

**systemd for deployment.** On an embedded Linux image, systemd is already there. It restarts crashed services, gives each one its own user and limits, and collects the logs. I added Docker Compose as well, but I see it as the development option.

## Energy management

Most of a battery-powered sensor's energy goes to the radio, and the rest mostly to waking up and measuring. So the cheapest message is the one you don't send. The node uses an adaptive sampler (`src/power/AdaptiveSampler.cpp`) with three rules:

1. **Deadband.** A reading is published only if it differs from the last published value by more than a threshold (0.5 °C for temperature, 0.05 bar for pressure).
2. **Backoff.** While the signal stays inside the deadband, the sampling interval doubles: 1 s, 2 s, 4 s, 8 s, up to 16 s. At the maximum, the driver goes into low-power mode (the `LOW_POWER` status bit). As soon as the value changes, the interval drops back to 1 s.
3. **Heartbeat.** Even when nothing changes, the node publishes once every 60 s, so the backend can tell "stable" apart from "dead".

`POWER_MODE=fixed` switches back to the old behaviour (one reading every 2 s) for comparison.

### Results

`tools/power_benchmark.cpp` replays one simulated hour for each sensor in both modes. It doesn't wait in real time, so it finishes in milliseconds, and both modes see the exact same signal (same random seed).

| Sensor | Mode | Samples | Messages | Messages/min | Time in low power |
|---|---|---|---|---|---|
| temp-01 | fixed 2 s | 1800 | 1800 | 30.0 | 0% |
| temp-01 | adaptive | 238 | 58 | 1.0 | 99% |
| temp-02 | fixed 2 s | 1800 | 1800 | 30.0 | 0% |
| temp-02 | adaptive | 235 | 57 | 0.9 | 99% |
| pressure-01 | fixed 2 s | 1800 | 1800 | 30.0 | 0% |
| pressure-01 | adaptive | 235 | 58 | 1.0 | 99% |

Across the three sensors that's 5400 → 173 messages (97% fewer) and 5400 → 708 samples (87% fewer). A 20-second run against a real broker matched the benchmark: 30 messages in fixed mode, 3 in adaptive mode.

I wouldn't quote the 97% as a general result, for a few reasons:

- **It depends on the signal.** My simulated machine is mostly calm with an occasional jump (1% chance per sample). A signal that keeps moving would save much less.
- **Most of the remaining messages are heartbeats.** About 58 of them per hour, so the heartbeat period is really the setting that decides the savings.
- **There is a latency cost.** At a 16 s interval, a sudden change can be noticed up to 16 s late. For an alarm sensor I'd keep `maxInterval` much shorter.
- **I counted messages, not joules.** Real numbers need a real board and a power meter. On a microcontroller, low power would also mean actually sleeping the CPU and turning the radio off, which a Linux process can't show.

## Reliability

Two weak spots from the first version are fixed:

- **Publish results are checked.** `publish()` returns a token (similar to a Java `Future`). Before, the code waited on it but ignored the result, so a timeout counted as a success. Now a reading only counts as sent when the broker acknowledges it (the QoS 1 PUBACK).
- **Reconnection with exponential backoff.** If the broker goes away, the node retries after 1 s, 2 s, 4 s, and so on, up to 30 s between attempts, so a fleet of devices doesn't hammer a broker that is restarting. The gateway uses paho's built-in reconnect and also retries if the broker is down when it starts.

I tested this by starting everything with the broker down, then starting it, killing it for 8 seconds and starting it again. Both sides reconnected on their own each time and `health_check.sh` went back to green.

The test also showed me something I hadn't thought about. The node got 42 acknowledgements, but only 33 readings reached the gateway. After the restart the sensors reconnected a few seconds before the gateway did, and the broker had no one to deliver those messages to. So QoS 1 guarantees delivery from the publisher to the broker, not to a subscriber that's offline. Fixing that needs a persistent session for the gateway (`clean_session=false`) and persistence on the broker. It's on the list below.

## Project layout

```
cpp-sensor-node/
  src/hal/            ISensorDriver, Register.h (bit helpers), SimulatedSensorDriver
  src/power/          AdaptiveSampler (deadband, backoff, heartbeat)
  src/Sensor.*        Sensor = id + type + driver
  src/Network.*       MQTT client with reconnect
  src/Log.h           thread-safe logging (one line at a time)
  src/main.cpp        one thread per sensor, SIGINT/SIGTERM handling
  tests/test_hal.cpp  unit tests (run with ctest)
  tools/power_benchmark.cpp
python-edge-gateway/  FastAPI app, MQTT consumer, Pydantic models, pytest tests
scripts/              run_local.sh, health_check.sh, analyze_logs.sh
deploy/               systemd units and install.sh
```

## Quick start

```bash
git clone https://github.com/cakareda/industrial-iot-telemetry.git
cd industrial-iot-telemetry
```

### Option A: native Linux (Ubuntu or WSL2)
This is the setup I actually use and test: Ubuntu 26.04 under WSL2, g++ 15, CMake 4.2, Python 3.14.

**1. Install the dependencies:**
```bash
sudo apt update
sudo apt install -y g++ cmake gdb libssl-dev \
    mosquitto mosquitto-clients \
    libpaho-mqtt-dev libpaho-mqttpp-dev python3-venv
```
The `mosquitto` package installs the broker as a systemd service listening on port 1883 (`systemctl status mosquitto`).

**2. Run everything with one script:**
```bash
./scripts/run_local.sh
```
It checks the broker, creates the Python venv, builds the C++ node, then starts the gateway and the node. `Ctrl+C` stops both cleanly.

**Or start the parts by hand.** Gateway, in terminal 1:
```bash
cd python-edge-gateway
python3 -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt
uvicorn main:app --port 8000
```
Sensor node, in terminal 2:
```bash
cd cpp-sensor-node
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/sensor_node
```
When it stops, each sensor prints a summary like `Sensor temp-01: 22 samples, 14 sent, 8 dropped, 0 read failures`.

**3. Watch the data:**
```bash
mosquitto_sub -t telemetry/readings -v            # raw MQTT messages
curl "localhost:8000/api/v1/telemetry?limit=5"    # what the gateway stored
```

### Option B: Docker Compose
```bash
docker compose up --build
```
This starts the broker, the gateway and the sensor node. I haven't been able to test this path since moving to MQTT (no Docker on my machine), so Option A is the reliable one.

### Configuration

| Variable | Used by | Default | Meaning |
|---|---|---|---|
| `MQTT_BROKER_URL` | sensor node | `tcp://localhost:1883` | broker address |
| `POWER_MODE` | sensor node | adaptive | `fixed` = one reading every 2 s |
| `SENSOR_FAULT_RATE` | sensor node | `0` | share of simulated reads that fail, e.g. `0.2` |
| `MQTT_BROKER_HOST`, `MQTT_BROKER_PORT` | gateway | `localhost`, `1883` | broker address |

## API

| Method | Endpoint | Description |
|---|---|---|
| GET | `/api/v1/telemetry` | Most recent readings, newest first (`?limit=1..500`, default 100) |
| GET | `/health` | Liveness check |
| POST | `/api/v1/telemetry` | Inject one reading by hand, for debugging (the sensors use MQTT) |

## Testing

**C++** (bit helpers, byte order, simulated driver, sampler, `Sensor` with a fake driver):
```bash
cd cpp-sensor-node
cmake -B build && cmake --build build
ctest --test-dir build --output-on-failure
./build/power_benchmark
```
The build uses `-Wall -Wextra -Wpedantic` and currently compiles without warnings.

**Python** (`/health`, ingestion, validation, ordering, `limit`):
```bash
cd python-edge-gateway
pytest
```

**Fault injection:** `SENSOR_FAULT_RATE=0.3 ./build/sensor_node` makes 30% of the reads fail. The node logs the status register (`0x05` = READY + ERROR) and keeps going.

## Helper scripts

| Script | What it does | Exit code |
|---|---|---|
| `run_local.sh` | Checks or starts the broker, sets up the venv, builds the node, starts gateway and node; `Ctrl+C` stops both | non-zero on failure |
| `health_check.sh` | Checks the broker, the gateway's `/health`, and that readings are arriving | `0` healthy, `1` failed |
| `analyze_logs.sh` | Counts problem lines in `logs/*.log` and lists the most frequent ones | `0` no errors, `1` errors, `2` no logs |

## Deployment with systemd

```bash
sudo ./deploy/install.sh                  # install or update, then start
systemctl status iot-gateway iot-sensor-node
journalctl -u iot-sensor-node -f          # follow the logs
sudo ./deploy/install.sh --uninstall      # remove everything
```

- The programs go to `/opt/iot-telemetry` and run as a system user `iot-telemetry` (no login shell, no home directory, not root).
- The sensor node has `Restart=always` and the gateway `Restart=on-failure`; both come back 2 s after a crash. I checked this by sending `SIGKILL` to the node: systemd restarted it with a new PID.
- `systemctl stop` sends `SIGTERM`, which the node catches to stop its threads before exiting.
- Configuration comes from `Environment=` lines, the same variables Docker Compose uses.

### Why isolate the services?
If one service has a bug or gets compromised, it shouldn't be able to damage the other one or the device.

| Mechanism | systemd unit (`deploy/*.service`) | Docker Compose |
|---|---|---|
| Unprivileged user | `User=iot-telemetry`, `NoNewPrivileges=yes` | `USER` in the Dockerfile (not set yet in this repo) |
| File system | `ProtectSystem=strict`, `ProtectHome=yes`, `PrivateTmp=yes` | separate container file system |
| Hardware access | `PrivateDevices=yes` (a real driver would get only its device, e.g. `/dev/i2c-1`) | `devices:` must be granted explicitly |
| Resources | `MemoryMax=64M`, `CPUQuota=25%` | `mem_limit`, `cpus` |
| Restart | `Restart=always` | `restart: always` |

Both rely on the same kernel features (cgroups and namespaces). systemd is lighter and usually already on an embedded image. Containers bring their own file system and dependencies, which makes updates reproducible.

## Known limits and next steps

What I'd do next, roughly in order:

- [ ] **Store and forward.** While the broker is unreachable, readings are dropped (and counted as `dropped`). A small on-device queue could keep them and send them after reconnecting.
- [ ] **Persistent session for the gateway** (`clean_session=false` plus broker persistence), so messages published while the gateway is offline aren't lost.
- [ ] **Security.** The broker accepts anonymous, unencrypted connections. A real deployment needs TLS and per-device credentials.
- [ ] **A JSON library.** The node builds its JSON by hand, which works for these fixed fields but would break on a sensor id with a quote in it.
- [ ] **One MQTT connection per node** instead of one per sensor thread.
- [ ] **Persistent storage** (SQLite on the device, or PostgreSQL) instead of an in-memory buffer.
- [ ] **CI** with GitHub Actions to build the C++ code and run both test suites on every push.
- [ ] **A real sensor** behind the HAL, for example a temperature sensor over I2C on a Raspberry Pi.

## License
MIT
