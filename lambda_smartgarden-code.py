
import json
import boto3

iot = boto3.client(
    "iot-data",
    endpoint_url="https://a374eyrnrn1c70-ats.iot.us-east-1.amazonaws.com"
)

def lambda_handler(event, context):
    print("Smart Garden message received:")
    print(json.dumps(event))

    moisture = event.get("moisture", 0)

    print(f"Soil moisture: {moisture}%")

    if moisture < 30:
        valve = "open"
    else:
        valve = "close"

    command = {
        "valve": valve
    }

    iot.publish(
        topic="smartgarden/valve/command",
        qos=1,
        payload=json.dumps(command)
    )

    print("Valve command published:")
    print(json.dumps(command))

    return {
        "statusCode": 200,
        "body": json.dumps({
            "message": "Smart Garden data processed",
            "moisture": moisture,
            "valve": valve
        })
    }
