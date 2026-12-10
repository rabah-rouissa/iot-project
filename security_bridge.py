import json
import paho.mqtt.client as mqtt
from influxdb_client import InfluxDBClient, Point
from influxdb_client.client.write_api import SYNCHRONOUS

# ---------- AWS IoT ----------
IOT_ENDPOINT = "a374eyrnrn1c70-ats.iot.us-east-1.amazonaws.com"
CLIENT_ID = "SmartSecurity_InfluxDB_Bridge"
TOPIC_EVENTS = "home/security/events"
TOPIC_STATUS = "home/security/status"
TOPIC_CMD = "home/security/cmd"

# ---------- InfluxDB (local) ----------
INFLUX_URL = "http://localhost:8086"
INFLUX_TOKEN = "ZejY5MzbRrpwtS3sD8EwQGJTEowxwXeAIJp1VyCmNd5sGUhF4cPpYDihHqFLKpOEUKucEZ_CPVb35nrqsLjHgw=="
INFLUX_ORG = "SmartGarden"          # case-sensitive
INFLUX_BUCKET = "security"

influx = InfluxDBClient(url=INFLUX_URL, token=INFLUX_TOKEN, org=INFLUX_ORG)
write_api = influx.write_api(write_options=SYNCHRONOUS)


def on_connect(client, userdata, flags, reason_code, properties):
    print("AWS IoT connect result:", reason_code)
    if reason_code == 0:
        client.subscribe([(TOPIC_EVENTS, 0), (TOPIC_STATUS, 0), (TOPIC_CMD, 0)])


def on_subscribe(client, userdata, mid, reason_codes, properties):
    # AWS answers with a failure code here if the policy denies a subscription
    for rc in reason_codes:
        print("Subscription result:", rc)


def on_disconnect(client, userdata, flags, reason_code, properties):
    print("Disconnected from AWS IoT:", reason_code, "(will retry)")


def on_message(client, userdata, msg):
    try:
        data = json.loads(msg.payload)

        if msg.topic == TOPIC_EVENTS:
            point = (
                Point("intrusion")
                .tag("thing", data["thing"])
                .tag("sensor", data["sensor"])
                .field("active", 1 if data["intrusion"] else 0)
                .field("uptime_s", int(data.get("uptime_s", 0)))
            )

        elif msg.topic == TOPIC_STATUS:
            point = (
                Point("status")
                .tag("thing", data["thing"])
                .field("motion", 1 if data["motion"] else 0)
                .field("door_open", 1 if data["door"] == "open" else 0)
                .field("window_open", 1 if data["window"] == "open" else 0)
                .field("siren", 1 if data["siren"] else 0)
            )

        elif msg.topic == TOPIC_CMD:
            command = data["siren"]
            if command not in ("on", "off"):
                print("Unknown siren command, ignored:", data)
                return
            point = (
                Point("siren_cmd")
                .tag("source", "cmd")
                .field("on", 1 if command == "on" else 0)
            )

        else:
            return

        write_api.write(bucket=INFLUX_BUCKET, record=point)
        print("Written:", msg.topic, data)

    except Exception as e:
        print("Error handling message:", e, "| payload:", msg.payload)


client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=CLIENT_ID)
client.tls_set(
    ca_certs="security-AmazonRootCA1.pem",
    certfile="security-bridge-cert.pem.crt",
    keyfile="security-bridge-private.pem.key",
)
client.on_connect = on_connect
client.on_subscribe = on_subscribe
client.on_disconnect = on_disconnect
client.on_message = on_message
client.reconnect_delay_set(min_delay=1, max_delay=30)

print("Starting security bridge...")
client.connect(IOT_ENDPOINT, 8883, keepalive=60)
client.loop_forever()