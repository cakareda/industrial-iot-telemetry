#!/usr/bin/env bash
# Starts the whole pipeline locally on Linux:
#   MQTT broker (if not already running) -> Python gateway -> C++ sensor node.
#
# Usage:   ./scripts/run_local.sh        (stop everything with Ctrl+C)
# Logs:    logs/gateway.log, logs/sensor-node.log, logs/build.log

# -e: stop on the first failing command
# -u: using an undefined variable is an error
# -o pipefail: a pipeline fails if any command in it fails
set -euo pipefail

# Folder of the repository, no matter where the script is started from.
REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"

# Settings. Each one can be overridden from outside, e.g. GATEWAY_PORT=9000 ./scripts/run_local.sh
LOG_DIR="${LOG_DIR:-$REPO_ROOT/logs}"
VENV_DIR="${VENV_DIR:-$REPO_ROOT/python-edge-gateway/.venv}"
BUILD_DIR="${BUILD_DIR:-$REPO_ROOT/cpp-sensor-node/build}"
BROKER_HOST="${MQTT_BROKER_HOST:-localhost}"
BROKER_PORT="${MQTT_BROKER_PORT:-1883}"
GATEWAY_PORT="${GATEWAY_PORT:-8000}"

log() {
    echo "[run_local] $*"
}

broker_is_up() {
    mosquitto_pub -h "$BROKER_HOST" -p "$BROKER_PORT" -t health/ping -m ping > /dev/null 2>&1
}

mkdir -p "$LOG_DIR"

# --- 1. MQTT broker ----------------------------------------------------------
if broker_is_up; then
    log "MQTT broker already running on $BROKER_HOST:$BROKER_PORT"
else
    log "Starting mosquitto in the background"
    mosquitto -d -c "$REPO_ROOT/mosquitto.conf"
    sleep 1
    broker_is_up || { log "Could not start the MQTT broker"; exit 1; }
fi

# --- 2. Python environment ---------------------------------------------------
if [ ! -e "$VENV_DIR" ]; then
    log "Creating Python virtual environment in $VENV_DIR"
    python3 -m venv "$VENV_DIR"
elif [ ! -x "$VENV_DIR/bin/python" ]; then
    # e.g. a venv created on Windows has Scripts\ instead of bin/
    log "$VENV_DIR exists but is not a Linux virtual environment."
    log "Delete it, or choose another folder with VENV_DIR=... ./scripts/run_local.sh"
    exit 1
fi
log "Installing Python dependencies"
"$VENV_DIR/bin/pip" install -q -r "$REPO_ROOT/python-edge-gateway/requirements.txt"

# --- 3. Build the C++ sensor node --------------------------------------------
log "Building the C++ sensor node (output in $LOG_DIR/build.log)"
{
    cmake -S "$REPO_ROOT/cpp-sensor-node" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release &&
    cmake --build "$BUILD_DIR"
} > "$LOG_DIR/build.log" 2>&1 || { log "Build failed, see $LOG_DIR/build.log"; exit 1; }

# --- 4. Stop everything we started when the script ends ----------------------
PIDS=()
cleanup() {
    log "Stopping services..."
    for pid in "${PIDS[@]}"; do
        kill "$pid" 2> /dev/null || true   # SIGTERM: both services shut down cleanly
    done
    wait 2> /dev/null || true
    log "Stopped. Logs are in $LOG_DIR"
}
trap cleanup EXIT          # runs on every exit, normal or not
trap 'exit 130' INT TERM   # Ctrl+C -> exit -> cleanup

# --- 5. Gateway ----------------------------------------------------------------
log "Starting gateway on port $GATEWAY_PORT"
(
    cd "$REPO_ROOT/python-edge-gateway"
    export MQTT_BROKER_HOST="$BROKER_HOST" MQTT_BROKER_PORT="$BROKER_PORT"
    exec "$VENV_DIR/bin/uvicorn" main:app --port "$GATEWAY_PORT"
) >> "$LOG_DIR/gateway.log" 2>&1 &
PIDS+=("$!")

# Wait up to 10 seconds for the gateway to answer on /health.
for _ in $(seq 1 20); do
    curl -fs "http://localhost:$GATEWAY_PORT/health" > /dev/null && break
    sleep 0.5
done
curl -fs "http://localhost:$GATEWAY_PORT/health" > /dev/null ||
    { log "Gateway did not become healthy, see $LOG_DIR/gateway.log"; exit 1; }

# --- 6. Sensor node ------------------------------------------------------------
log "Starting sensor node"
MQTT_BROKER_URL="tcp://$BROKER_HOST:$BROKER_PORT" "$BUILD_DIR/sensor_node" \
    >> "$LOG_DIR/sensor-node.log" 2>&1 &
PIDS+=("$!")

log "Running. Try: curl \"localhost:$GATEWAY_PORT/api/v1/telemetry?limit=5\"  (Ctrl+C to stop)"

# Wait until one of the services exits (or Ctrl+C is pressed).
wait -n
log "A service exited unexpectedly"
exit 1
