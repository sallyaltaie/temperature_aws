# Temperature Monitor

An individual portfolio project for the **IoT and Cloud Services** course at Nackademin. An ESP32-S3 collects temperature readings from a DHT11 sensor, sends them to AWS, and displays the latest reading and recent history on a web dashboard.

## Use case

A facilities coordinator wants to check whether a classroom gets too warm or too cold during the day. They need to see the latest reading, when it arrived, and how the temperature has changed over time. During troubleshooting, an operator can shorten the measurement interval remotely and check that the device has applied it.

## Architecture
![Temperature Monitor architecture](docs/temperature-monitor-architecture.svg)

The DHT11 connects to the ESP32-S3 on GPIO48. The ESP32 connects to Wi-Fi and publishes temperature readings directly to **AWS IoT Core** over MQTT with TLS. IoT Core acts as the cloud gateway.

1. The ESP32 publishes JSON containing the device ID, temperature, and unit.
2. An IoT Rule adds a reception timestamp and writes each reading to the `TemperatureMeasurements` DynamoDB table.
3. The `GetTemperatureMeasurements` Lambda function queries the latest 50 readings for the sensor using `deviceId` as the partition key and `receivedAt` as the sort key. It returns the readings in chronological order.
4. The dashboard, hosted on AWS Amplify, requests the readings through `GET /measurements` in API Gateway. It displays the latest reading, the lowest and highest values in the returned data, and a history chart. **Refresh readings** makes a new request.

### MQTT topics and device management

| Topic | Purpose |
`telemetry/sensor-c101-temp-01` | Periodic temperature readings |
`events/sensor-c101-temp-01/button` | A `button_pressed` event when the onboard BOOT button is pressed |

The BOOT button is read on GPIO0. The firmware debounces the input and publishes when it detects a stable press. The button event is separate from the periodic temperature readings.

AWS IoT Device Shadow stores the desired measurement interval. The device applies a valid `desired.intervalSeconds` value and reports the applied value in `reported.intervalSeconds`. On reconnect, it requests the saved shadow so the interval can be restored after a restart.

## Security

- The device authenticates to AWS IoT Core with an X.509 certificate over TLS. Its IoT policy scopes MQTT actions to the topics the device needs.
- The Lambda execution role has permission to query the temperature table. The IoT Rule uses a separate role to write measurements.
- Keep `AwsConfig.h` and the device private key local. Check that the config file is ignored before committing.
- API Gateway CORS allows browser requests from the configured dashboard origin. The current demo read endpoint is reachable without a sign-in. For a restricted deployment, require authentication for reading measurements and limit shadow updates to authorized operators.

## Run locally

### ESP32 firmware

1. Open `temperature_aws.ino` in Arduino IDE and select **ESP32-S3 Dev Module**.
2. Install the project's dependencies, including ESP32MQTTClient, ArduinoJson and the DHT sensor library.
3. Create a local `AwsConfig.h` with your IoT endpoint, client ID, MQTT topic, root CA, device certificate and matching private key. Configure Wi-Fi through the device setup flow and upload the sketch.
4. Open Serial Monitor at **115200 baud** to check the Wi-Fi and MQTT connection.

### Dashboard

Set `apiUrl` in `dashboard/index.html` to the full API Gateway URL ending in `/measurements`. From the repository root, run:

```bash
cd dashboard
python3 -m http.server 8000 --bind 127.0.0.1
```

Open `http://localhost:8000`. For the hosted dashboard, Amplify uses `dashboard` as its artifact base directory. API Gateway CORS includes the origin used to open the dashboard.

## Verification

| Check | Observed result |
| --- | --- |
| ESP32 publishes temperature | The MQTT test client receives the sensor's JSON readings. |
| IoT Rule stores readings | DynamoDB contains the sensor ID, reception timestamp, value and unit. |
| Device Shadow applies and restores an interval | AWS shows the applied value in `reported`. After restart, the ESP32 retrieves the saved interval. |
| BOOT button triggers an event | The MQTT test client receives `button_pressed` on the event topic. |
| Dashboard reads stored data | `GET /measurements` returns JSON, and the published Amplify dashboard displays the latest reading and history. |

## Design trade-offs

**Scaling.** At one measurement every 120 seconds, one sensor produces 720 readings per day. One hundred sensors would produce 72,000. The current Lambda query is tied to a single device ID. A multi-room version would accept an authorized device selection, provision credentials per device, and review database capacity and API traffic based on the expected workload.

**Storage.** DynamoDB supports querying the recent readings for a specific device in timestamp order. S3 is an alternative for archiving batches of raw readings. Serving recent per-device history from archived files would require an additional query or processing step.

**Visualization.** The custom dashboard is built around a single task: checking one room's latest temperature and recent history. A tool such as Grafana would be an alternative if the operators needed more configurable views across many rooms.

### S3 archive test

I added a separate AWS IoT Core rule to archive raw MQTT telemetry in a
private Amazon S3 bucket. I verified the flow by downloading a timestamped
JSON file containing a 25.3 °C reading from `sensor-c101-temp-01`.

DynamoDB serves the dashboard because the API can query readings by device
and timestamp. S3 stores the original MQTT payloads as files for archiving.

![Temperature reading saved as JSON in Amazon S3](images/s3-archive-test.png)

### Author 
Sally Altaie