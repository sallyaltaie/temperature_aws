# Temperature Monitor

A home temperature monitor built with an **ESP32-S3**, a **DHT11 sensor** and **AWS**.

The React dashboard shows temperature readings and lets me change how often the sensor sends data.

## Dashboard

![Temperature dashboard showing readings and history](images/dashboard.png)

## Features

- Email sign-in with Amazon Cognito.
- Latest temperature, history chart and measurement table.
- Lowest, highest and average temperature from the displayed readings.
- Remote measurement interval changes through AWS Device Shadow.
- Discord alerts when the temperature exceeds **25 °C**.
- Discord notifications when the sensor connects or disconnects.

## How it works

![Project architecture](docs/temp-monitor-architecture.svg)

1. The DHT11 measures temperature through GPIO48 on the ESP32.
2. The ESP32 sends readings to AWS IoT Core using MQTT over TLS.
3. An IoT rule invokes a Lambda function that saves readings through Amplify Data into DynamoDB.
4. The dashboard accesses the user's data through AWS AppSync.

Example message on `telemetry/sensor-c101-temp-01`:

```json
{
  "deviceId": "sensor-c101-temp-01",
  "value": 24.5,
  "unit": "°C"
}
```

### Changing the measurement interval

The dashboard accepts **10–3600 seconds**.

- **Desired:** the interval requested by the user.
- **Reported:** the interval the ESP32 confirms it has applied.

These values are stored in Device Shadow under `intervalSeconds`. The ESP32 retrieves its saved Shadow after reconnecting.

### Discord notifications

Temperature alerts have a **ten-minute pause per device** between attempts. A failed delivery also starts the pause.

Connection notifications use AWS IoT connection events. Before sending an offline notification, Lambda waits ten seconds and checks whether the sensor has reconnected.

The dashboard's Online/Offline status is different: it is calculated from the time of the latest reading. A sensor can be connected without sending measurements.

## Project structure

| Path | Purpose |
| --- | --- |
| `temperature_aws.ino` and root C++ files | ESP32 firmware |
| `webapp/src/` | React dashboard |
| `webapp/amplify/` | Authentication, data models and backend functions |
| `lambda/` | Python functions for Discord notifications |
| `docs/aws/` | IoT rules, configuration and permissions |
| `dashboard/` | Earlier static dashboard using API Gateway |

## Run locally

### ESP32

1. Open `temperature_aws.ino` in Arduino IDE.
2. Select **ESP32-S3 Dev Module**.
3. Install ESP32MQTTClient, ArduinoJson and the DHT sensor library with its dependencies.
4. Create a local `AwsConfig.h` with your AWS endpoint and device credentials.
5. Upload the sketch and open Serial Monitor at **115200 baud**.

If Wi-Fi setup fails, connect to `Sally-ESP-Setup` and open `http://192.168.4.1`. BLE configuration is also available.

### Dashboard

The Amplify backend must already be deployed. Download its branch-specific `amplify_outputs.json` and place it in `webapp/`.

From the repository root:

```bash
cd webapp
npm ci
npm run dev
```

Sign in with the account that owns `sensor-c101-temp-01`. Register the device if it has not already been registered.

To build the frontend:

```bash
npm run build
```

Amplify Hosting uses `amplify.yml` for deployment. The Python functions and IoT rules are configured separately in **Frankfurt (`eu-central-1`)**.

See [AWS setup and IoT rules](docs/aws/iot-rules.json) for details.

## Security

- MQTT communication uses TLS and an X.509 device certificate.
- IoT policies and IAM roles restrict resource access.
- Cognito and owner-based authorization protect the React application's data.
- Interval updates require a device ownership check.
- Private keys, `AwsConfig.h` and Discord webhook URLs stay outside Git.
- S3 public access is blocked.

Dashboard registration does not prove physical ownership or create an IoT Thing. Secure device claiming is a future improvement.

The earlier API Gateway demo endpoint is public and is separate from the authenticated React application.

## Tests and limitations

I verified real readings in the dashboard, interval updates and restoration after restart, BOOT button events, Discord temperature alerts, the alert pause, and online/offline notifications.

S3 archiving was tested successfully; its rule is currently paused.

The dashboard displays up to **50 most recent loaded readings**. This does not delete older data or limit database fetching to 50 records.

The project currently supports one home sensor. Measurements are not queued locally during outages, and reliable notification retries are not implemented. A 5 USD budget notification is configured, but it is not a spending cap.

Test images: [temperature alert](images/discord-alerts.png), [alert pause](images/discord-cooldown.png) and [S3 archive](images/s3-archive-test.png).

## Author

Sally Altaie  

