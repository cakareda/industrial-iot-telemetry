#!/usr/bin/env bash
# Installs the gateway and the sensor node as systemd services.
#
# Usage:   sudo ./deploy/install.sh              install (or update) and start
#          sudo ./deploy/install.sh --uninstall  stop and remove everything
#
# Layout after installation:
#   /opt/iot-telemetry/bin/sensor_node        C++ binary
#   /opt/iot-telemetry/gateway/               Python code + its own venv
#   /etc/systemd/system/iot-*.service         the two unit files
# Both services run as the unprivileged system user "iot-telemetry".

set -euo pipefail

REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PREFIX=/opt/iot-telemetry
SERVICE_USER=iot-telemetry
UNITS=(iot-gateway.service iot-sensor-node.service)

log() {
    echo "[install] $*"
}

# Installing system services needs root.
if [ "$(id -u)" -ne 0 ]; then
    echo "Please run with sudo: sudo $0 $*" >&2
    exit 1
fi

# --- Uninstall -----------------------------------------------------------------
if [ "${1:-}" = "--uninstall" ]; then
    log "Stopping and removing services"
    systemctl disable --now "${UNITS[@]}" 2> /dev/null || true
    for unit in "${UNITS[@]}"; do
        rm -f "/etc/systemd/system/$unit"
    done
    systemctl daemon-reload
    rm -rf "$PREFIX"
    if id "$SERVICE_USER" > /dev/null 2>&1; then
        userdel "$SERVICE_USER"
    fi
    log "Uninstalled"
    exit 0
fi

# --- 1. Service user -------------------------------------------------------------
# A "system" user: no password, no home folder, cannot log in.
if ! id "$SERVICE_USER" > /dev/null 2>&1; then
    log "Creating system user $SERVICE_USER"
    useradd --system --no-create-home --shell /usr/sbin/nologin "$SERVICE_USER"
fi

# --- 2. Sensor node binary -------------------------------------------------------
BINARY="$REPO_ROOT/cpp-sensor-node/build/sensor_node"
# Always (re)build, so an update never installs an old binary. CMake only
# recompiles what changed. Build as the normal user who called sudo, so
# build/ is not owned by root.
log "Building the C++ sensor node"
sudo -u "${SUDO_USER:-root}" cmake -S "$REPO_ROOT/cpp-sensor-node" \
    -B "$REPO_ROOT/cpp-sensor-node/build" -DCMAKE_BUILD_TYPE=Release > /dev/null
sudo -u "${SUDO_USER:-root}" cmake --build "$REPO_ROOT/cpp-sensor-node/build" > /dev/null
log "Installing sensor node to $PREFIX/bin"
# Stop the old version first, so its binary can be replaced on an update.
systemctl stop "${UNITS[@]}" 2> /dev/null || true
install -d "$PREFIX/bin"
install -m 755 "$BINARY" "$PREFIX/bin/sensor_node"

# --- 3. Gateway code and its virtual environment -----------------------------------
log "Installing gateway to $PREFIX/gateway"
install -d "$PREFIX/gateway"
for f in main.py models.py storage.py mqtt_consumer.py requirements.txt; do
    install -m 644 "$REPO_ROOT/python-edge-gateway/$f" "$PREFIX/gateway/$f"
done
if [ ! -x "$PREFIX/gateway/.venv/bin/python" ]; then
    python3 -m venv "$PREFIX/gateway/.venv"
fi
log "Installing Python dependencies"
"$PREFIX/gateway/.venv/bin/pip" install -q -r "$PREFIX/gateway/requirements.txt"
# Files belong to root and are only readable by the service:
# the service cannot modify its own code.

# --- 4. systemd units ----------------------------------------------------------------
log "Installing systemd units"
for unit in "${UNITS[@]}"; do
    install -m 644 "$REPO_ROOT/deploy/$unit" "/etc/systemd/system/$unit"
done
systemctl daemon-reload                 # tell systemd to re-read unit files
systemctl enable --now "${UNITS[@]}"    # start now and at every boot

sleep 2
systemctl --no-pager --lines=0 status "${UNITS[@]}" || true
log "Done. Logs: journalctl -u iot-gateway -u iot-sensor-node -f"
