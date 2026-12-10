import os
import boto3
from datetime import datetime, timezone

sns = boto3.client("sns")

def lambda_handler(event, context):
    thing = event.get("thing", "unknown")
    sensor = event.get("sensor", "unknown")
    uptime = event.get("uptime_s", "n/a")
    now = datetime.now(timezone.utc).strftime("%Y-%m-%d %H:%M:%S UTC")

    message = (
        f"Intrusion detected!\n"
        f"Device: {thing}\n"
        f"Sensor: {sensor}\n"
        f"Device uptime: {uptime} s\n"
        f"Time: {now}"
    )

    sns.publish(
        TopicArn=os.environ["TOPIC_ARN"],
        Subject=f"Intrusion detected ({sensor})",
        Message=message
    )
    return {"status": "notification sent"}