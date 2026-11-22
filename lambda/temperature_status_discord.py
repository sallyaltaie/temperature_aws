import json
import os
import time
import urllib.error
import urllib.request

import boto3
from botocore.exceptions import ClientError


TABLE_NAME = os.environ['TABLE_NAME']
DEVICE_ID = os.environ['DEVICE_ID']
WEBHOOK_URL = os.environ['DISCORD_WEBHOOK_URL']
OFFLINE_DELAY_SECONDS = 10

table = boto3.resource('dynamodb').Table(TABLE_NAME)


def send_discord_message(device_id, status, timestamp):
    """Send a connection status message to Discord."""
    online = status == 'connected'
    title = '🟢 Sensor online' if online else '🔴 Sensor offline'
    description = (
        'Connected to AWS IoT Core.'
        if online else 'Disconnected from AWS IoT Core.'
    )
    message = {
        'content': (
            f'{title}\nDevice: `{device_id}`\n'
            f'{description}\nEvent time: <t:{timestamp // 1000}:F>'
        ),
        'allowed_mentions': {'parse': []},
    }
    request = urllib.request.Request(
        WEBHOOK_URL,
        data=json.dumps(message).encode('utf-8'),
        headers={
            'Content-Type': 'application/json',
            'User-Agent': 'TemperatureMonitor/1.0',
        },
        method='POST',
    )
    try:
        with urllib.request.urlopen(request, timeout=5) as response:
            if response.status not in (200, 204):
                raise RuntimeError('Discord did not accept the message.')
    except urllib.error.HTTPError as error:
        raise RuntimeError(f'Discord returned HTTP {error.code}.') from None
    except urllib.error.URLError:
        raise RuntimeError('Could not connect to Discord.') from None


def lambda_handler(event, context):
    device_id = event.get('clientId')
    status = event.get('eventType')
    timestamp = event.get('timestamp')

    # Only handle connection events for our own device.
    if device_id != DEVICE_ID:
        return {'status': 'Ignored: different device'}
    if status not in ('connected', 'disconnected'):
        return {'status': 'Ignored: unsupported event'}
    if type(timestamp) is not int or timestamp <= 0:
        raise ValueError('A valid event timestamp is required.')

    # Save only events newer than the currently stored event.
    try:
        result = table.update_item(
            Key={'deviceId': device_id},
            UpdateExpression='SET #status = :status, lastEventAt = :time',
            ConditionExpression=(
                'attribute_not_exists(lastEventAt) OR lastEventAt < :time'
            ),
            ExpressionAttributeNames={'#status': 'connectionStatus'},
            ExpressionAttributeValues={':status': status, ':time': timestamp},
            ReturnValues='ALL_OLD',
        )
    except ClientError as error:
        if error.response['Error']['Code'] == 'ConditionalCheckFailedException':
            return {'status': 'Ignored: duplicate or older event'}
        raise

    previous_status = result.get('Attributes', {}).get('connectionStatus')
    if status == 'connected' and previous_status == 'connected':
        return {'status': 'Already connected'}

    # Allow a quick reconnection before notifying about a disconnection.
    if status == 'disconnected':
        time.sleep(OFFLINE_DELAY_SECONDS)

    current = table.get_item(
        Key={'deviceId': device_id},
        ConsistentRead=True,
    ).get('Item', {})
    if (
        current.get('lastEventAt') != timestamp
        or current.get('connectionStatus') != status
    ):
        return {'status': 'Skipped: a newer connection event arrived'}

    send_discord_message(device_id, status, timestamp)
    return {'status': f'Discord notification sent: {status}'}
