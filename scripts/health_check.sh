#!/usr/bin/env bash
# Checks that the pipeline is healthy.
#
# Usage:     ./scripts/health_check.sh
# Exit code: 0 = all checks passed, 1 = at least one check failed
#
# The exit code is what makes this script useful for other tools:
# systemd, cron, CI or a monitoring system only look at 0 / non-zero.

# No -e here: we want to run every check, even after one has failed.
set -uo pipefail

GATEWAY_URL="${GATEWAY_URL:-http://localhost:8000}"
BROKER_HOST="${MQTT_BROKER_HOST:-localhost}"
BROKER_PORT="${MQTT_BROKER_PORT:-1883}"

failures=0

# check "<description>" <command...>
# Runs the command, prints OK or FAIL, and counts failures.
check() {
    local name="$1"
    shift
    if "$@" > /dev/null 2>&1; then
        echo "OK    $name"
    else
        echo "FAIL  $name"
        failures=$((failures + 1))
    fi
}

gateway_is_up() {
    curl -fsS --max-time 3 "$GATEWAY_URL/health"
}

broker_is_up() {
    mosquitto_pub -h "$BROKER_HOST" -p "$BROKER_PORT" -t health/ping -m ping
}

telemetry_is_flowing() {
    # The gateway has stored at least one reading.
    curl -fsS --max-time 3 "$GATEWAY_URL/api/v1/telemetry?limit=1" | grep -q '"sensor_id"'
}

check "MQTT broker reachable ($BROKER_HOST:$BROKER_PORT)" broker_is_up
check "gateway /health ($GATEWAY_URL)" gateway_is_up
check "gateway has received telemetry" telemetry_is_flowing

if [ "$failures" -eq 0 ]; then
    echo "All checks passed"
    exit 0
else
    echo "$failures check(s) failed"
    exit 1
fi
