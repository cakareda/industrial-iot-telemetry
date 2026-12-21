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

    client.on_connect = on_connect
    client.on_message = on_message
    return client


def start(buffer: TelemetryBuffer) -> mqtt.Client | None:
    host = os.environ.get("MQTT_BROKER_HOST", "localhost")
    port = int(os.environ.get("MQTT_BROKER_PORT", "1883"))
    client = build_client(buffer)
    try:
        client.connect(host, port)
    except OSError as exc:
        logger.warning("Could not connect to MQTT broker %s:%s (%s)", host, port, exc)
        return None
    client.loop_start()
    return client
