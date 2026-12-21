import logging
import os

import paho.mqtt.client as mqtt
from pydantic import ValidationError

from models import TelemetryReading
from storage import TelemetryBuffer

logger = logging.getLogger(__name__)
TOPIC = "telemetry/readings"


def build_client(buffer: TelemetryBuffer) -> mqtt.Client:
    client = mqtt.Client(callback_api_version=mqtt.CallbackAPIVersion.VERSION2)

    def on_connect(client, userdata, flags, reason_code, properties=None):
        logger.info("Connected to MQTT broker (%s), subscribing to %s", reason_code, TOPIC)
        client.subscribe(TOPIC, qos=1)

    def on_message(client, userdata, msg):
        try:
            reading = TelemetryReading.model_validate_json(msg.payload)
        except ValidationError as exc:
            # Keep it on one line so log analysis can count it.
            logger.warning(
                "Dropping invalid telemetry payload (%d invalid fields): %r",
                exc.error_count(),
                msg.payload[:200],
            )
            return
        buffer.add(reading)

    def on_disconnect(client, userdata, flags, reason_code, properties=None):
        logger.warning("Disconnected from MQTT broker (%s), paho will reconnect", reason_code)

    client.on_connect = on_connect
    client.on_message = on_message
    client.on_disconnect = on_disconnect
    # Wait 1 s before the first reconnect attempt, doubling up to 30 s.
    client.reconnect_delay_set(min_delay=1, max_delay=30)
    return client


def start(buffer: TelemetryBuffer) -> mqtt.Client:
    host = os.environ.get("MQTT_BROKER_HOST", "localhost")
    port = int(os.environ.get("MQTT_BROKER_PORT", "1883"))
    client = build_client(buffer)
    # connect_async + loop_start: the background thread keeps retrying until
    # the broker is reachable, also when it is down at startup. (A plain
    # connect() would fail once and never try again.)
    logger.info("Connecting to MQTT broker %s:%s", host, port)
    client.connect_async(host, port)
    client.loop_start()
    return client
