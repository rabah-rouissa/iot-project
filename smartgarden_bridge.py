import json
import paho.mqtt.client as mqtt
from influxdb_client import InfluxDBClient, Point
from influxdb_client.client.write_api import SYNCHRONOUS

# ---------- AWS IoT ----------
IOT_ENDPOINT = "a374eyrnrn1c70-ats.iot.us-east-1.amazonaws.com"
CLIENT_ID = "SmartGarden_InfluxDB_Bridge"
TOPIC_MOISTURE = "smartgarden/moisture"
TOPIC_VALVE = "smartgarden/valve/command"

# ---------- InfluxDB (local) ----------
INFLUX_URL = "http://localhost:8086"
INFLUX_TOKEN = "ZejY5MzbRrpwtS3sD8EwQGJTEowxwXeAIJp1VyCmNd5sGUhF4cPpYDihHqFLKpOEUKucEZ_CPVb35nrqsLjHgw=="
INFLUX_ORG = "SmartGarden"          # case-sensitive
INFLUX_BUCKET = "smartgarden"

influx = InfluxDBClient(url=INFLUX_URL, token=INFLUX_TOKEN, org=INFLUX_ORG)
write_api = influx.write_api(write_options=SYNCHRONOUS)


def on_connect(client, userdata, flags, reason_code, properties):
    print("AWS IoT connect result:", reason_code)
    if reason_code == 0:
        client.subscribe([(TOPIC_MOISTURE, 0), (TOPIC_VALVE, 0)])


def on_subscribe(client, userdata, mid, reason_codes, properties):
    # AWS answers with a failure code here if the policy denies a subscription
    for rc in reason_codes:
        print("Subscription result:", rc)


def on_disconnect(client, userdata, flags, reason_code, properties):
    print("Disconnected from AWS IoT:", reason_code, "(will retry)")


def on_message(client, userdata, msg):
    try:
        data = json.loads(msg.payload)

        if msg.topic == TOPIC_MOISTURE:
            point = (
                Point("moisture")
                .tag("deviceId", data["deviceId"])
                .field("moisture", int(data["moisture"]))
            )

        elif msg.topic == TOPIC_VALVE:
            command = data["valve"]
            if command not in ("open", "close"):
                print("Unknown valve command, ignored:", data)
                return
            point = (
                Point("valve")
                .tag("source", "lambda")
                .field("open", 1 if command == "open" else 0)
            )

        else:
            return

        write_api.write(bucket=INFLUX_BUCKET, record=point)
        print("Written:", msg.topic, data)

    except Exception as e:
        print("Error handling message:", e, "| payload:", msg.payload)


client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=CLIENT_ID)
client.tls_set(
    ca_certs="AmazonRootCA1.pem",
    certfile="bridge-cert.pem.crt",
    keyfile="bridge-private.pem.key",
)
client.on_connect = on_connect
client.on_subscribe = on_subscribe
client.on_disconnect = on_disconnect
client.on_message = on_message
client.reconnect_delay_set(min_delay=1, max_delay=30)

print("Starting bridge...")
client.connect(IOT_ENDPOINT, 8883, keepalive=60)
client.loop_forever()