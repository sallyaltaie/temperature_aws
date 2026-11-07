import json
import math
import os
import time
import urllib.error
import urllib.request

import boto3
from botocore.exceptions import ClientError


alert_table = boto3.resource("dynamodb").Table(
    "TemperatureAlertState"
)

TEMPERATURE_THRESHOLD = 25.0
ALERT_INTERVAL_SECONDS = 600


def lambda_handler(event, context):
    device_id = event.get("deviceId")
    temperature = event.get("value")

    if not isinstance(device_id, str) or not device_id:
        raise ValueError("A deviceId is required.")

    if (
        isinstance(temperature, bool)
        or not isinstance(temperature, (int, float))
        or not math.isfinite(temperature)
    ):
        raise ValueError("Temperature must be a finite number.")

    if temperature <= TEMPERATURE_THRESHOLD:
        return {"status": "Below alert threshold"}

    webhook_url = os.environ["DISCORD_WEBHOOK_URL"]
    now = int(time.time())

    # Reserve one alert attempt per device every ten minutes.
    try:
        alert_table.update_item(
            Key={"deviceId": device_id},
            UpdateExpression=(
                "SET nextAlertAt = :next, lastAttemptAt = :now"
            ),
            ConditionExpression=(
                "attribute_not_exists(nextAlertAt) "
                "OR nextAlertAt <= :now"
            ),
            ExpressionAttributeValues={
                ":now": now,
                ":next": now + ALERT_INTERVAL_SECONDS,
            },
        )
    except ClientError as error:
        if (
            error.response["Error"]["Code"]
            == "ConditionalCheckFailedException"
        ):
            return {"status": "Alert skipped: cooldown active"}
        raise

    message = {
        "content": (
            f"🌡️ High temperature alert\n"
            f"Device: {device_id}\n"
            f"Temperature: {temperature:.1f} °C\n"
            f"Threshold: {TEMPERATURE_THRESHOLD:.1f} °C"
        ),
        "allowed_mentions": {"parse": []},
    }

    request = urllib.request.Request(
        webhook_url,
        data=json.dumps(message).encode("utf-8"),
        headers={
            "Content-Type": "application/json",
            "User-Agent": "TemperatureMonitor/1.0",
        },
        method="POST",
    )

    try:
        with urllib.request.urlopen(request, timeout=5) as response:
            print(f"Discord response status: {response.status}")
    except urllib.error.HTTPError as error:
        raise RuntimeError(
            f"Discord returned HTTP {error.code}."
        ) from None
    except (urllib.error.URLError, TimeoutError):
        raise RuntimeError("Could not connect to Discord.") from None

    return {"status": "Alert sent"}