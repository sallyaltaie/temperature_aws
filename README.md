# Temperature Monitor

I built a classroom temperature monitor with an ESP32-S3 and a DHT11 sensor. A web dashboard shows the latest reading and recent history. Temperatures above 25 °C trigger a Discord alert, and the measurement interval can be changed remotely through AWS Device Shadow.

## How it works

![Temperature Monitor architecture](docs/temperature-monitor-architecture.svg)

The DHT11 connects to GPIO48 on the ESP32-S3. The ESP32 publishes JSON readings over Wi-Fi to AWS IoT Core using MQTT with TLS.

- **Temperature history.** An IoT rule adds a reception timestamp and saves each reading in DynamoDB. The table uses `deviceId` as its partition key and `receivedAt` as its numeric sort key.
- **Dashboard.** API Gateway calls the `GetTemperatureMeasurements` Lambda function, which queries the latest 50 readings. The dashboard is hosted on Amplify and displays the latest value and a history chart.
- **Archive.** A separate IoT rule saves raw JSON messages in a private S3 bucket. I paused this rule after verifying that files were saved.
- **Alerts.** An IoT rule invokes `TemperatureDiscordAlert` when a reading exceeds 25 °C. The function uses DynamoDB to limit alert attempts to one per device every ten minutes, then sends a Discord message through a webhook. A new reading above the threshold is needed to trigger the next alert after the pause.

![Temperature alerts received in Discord](images/discord-alerts.png)

The alert function is saved in `lambda/temperature_discord_alert.py`. Its webhook URL is stored in the Lambda environment variable `DISCORD_WEBHOOK_URL`. A failed delivery also starts the ten-minute pause.

## Device management

| MQTT topic | Purpose |
| --- | --- |
| `telemetry/sensor-c101-temp-01` | Periodic temperature readings |
| `events/sensor-c101-temp-01/button` | A debounced BOOT button event from GPIO0 |

To change the interval, update `state.desired.intervalSeconds` in the device's Classic Shadow. The ESP32 accepts 10–3600 seconds and writes the applied value to `state.reported.intervalSeconds`. After reconnecting, it waits for its subscription acknowledgements before requesting the saved Shadow.

## Security

- The device uses an X.509 certificate and private key over TLS. Its IoT policy allows its specific client ID and required MQTT topics.
- IAM roles grant each function and rule the permissions it needs. S3 public access is blocked.
- `AwsConfig.h`, private keys and the Discord webhook URL stay outside GitHub.
- The dashboard's demo read endpoint is public. Restricted access would require API authentication and authorization. CORS is configured for the dashboard origins.

## Run locally

1. Open `temperature_aws.ino` in Arduino IDE and select **ESP32-S3 Dev Module**.
2. Install ESP32MQTTClient, ArduinoJson and the DHT sensor library with its dependencies.
3. Create a local `AwsConfig.h` with your AWS endpoint, client ID, MQTT topic and certificates. Upload the sketch, configure Wi-Fi through the device setup flow and open Serial Monitor at **115200 baud**.
4. Set `apiUrl` in `dashboard/index.html` to your API Gateway URL ending in `/measurements`. Allow `http://localhost:8000` in API Gateway CORS, then run the following from the repository root.

```bash
cd dashboard
python3 -m http.server 8000 --bind 127.0.0.1
```

Open [http://localhost:8000](http://localhost:8000). The AWS tables, rules, Lambda functions and API are configured separately in the AWS console.

## What I tested

| Test | Result |
| --- | --- |
| Telemetry and dashboard | Readings reached IoT Core, were stored in DynamoDB and appeared on the Amplify dashboard. |
| S3 archive | A downloaded JSON file contained a 25.3 °C reading. |
| Device Shadow | The interval changed to 120 seconds and was restored after a restart. |
| BOOT button | The MQTT test client received a button event. |
| Discord alert | Both a manual Lambda test and live telemetry produced an alert. |
| Alert pause | A second Lambda test returned `Alert skipped: cooldown active`. |

Test screenshots are available for the [S3 archive](images/s3-archive-test.png) and [alert pause](images/discord-cooldown.png).

## Design choices

**Storage.** DynamoDB lets the API query recent readings by device and timestamp. S3 stores raw files for archiving. At a larger scale, I would batch readings and choose retention and storage classes based on how often the data is needed. This would separate frequently accessed hot data from older warm and cold data.

**Scaling.** At a 120-second interval, one sensor produces 720 readings per day. One hundred sensors would produce 72,000. Supporting more rooms would require credentials per device, broader routing rules, authorized device selection in the API and capacity planning. The alert table already applies the pause per device across Lambda invocations.

**Costs and limitations.** The alert table uses 1 provisioned read unit and 1 write unit, with auto scaling off. I set a 5 USD budget for notifications, but costs can exceed that amount. Qualifying readings still invoke Lambda during the alert pause. For a production deployment, I would review sensor accuracy, missing readings, alert delivery retries and access control. Grafana could provide more configurable views across multiple rooms.

## Author
Sally Altaie
