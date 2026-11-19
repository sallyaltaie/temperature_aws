# Temperature Monitor

I built a home temperature monitor with an ESP32-S3 and a DHT11 sensor. A React dashboard shows the latest temperature and recent history. Temperatures above 25 °C trigger a Discord alert, and the measurement interval can be changed remotely through AWS Device Shadow.

## How it works

![Temperature Monitor architecture](docs/temp-monitor-architecture.svg)

The DHT11 connects to GPIO48 on the ESP32-S3. The ESP32 publishes JSON readings over Wi-Fi to AWS IoT Core using MQTT with TLS.

- Temperature history. An IoT rule adds a reception timestamp and invokes graphqlIoTCoreTelemetry. The function looks up the registered device and saves the reading with its owner through Amplify Data into DynamoDB.
- Dashboard. The React application uses Amplify Data and AWS AppSync to access the signed-in user's devices and readings. It displays the latest temperature, a chart, a measurement table, and the lowest, highest and average temperature from the displayed readings.
- Device Shadow. The dashboard invokes updateDeviceShadow to request a new measurement interval. An IoT rule forwards Shadow updates to storeDeviceShadow, which saves the desired and reported values for the dashboard.
- Archive. A separate IoT rule saves raw JSON messages in a private S3 bucket. I paused this rule after verifying that files were saved.
- Alerts. An IoT rule invokes TemperatureDiscordAlert when a reading exceeds 25 °C. The function uses DynamoDB to limit alert attempts to one per device every ten minutes, then sends a Discord message through a webhook. A new reading above the threshold is needed to trigger the next alert after the pause.

![Temperature alerts received in Discord](images/discord-alerts.png)

The React dashboard in webapp/ uses separate Amplify Data tables.

The alert function is saved in `lambda/temperature_discord_alert.py`. Its webhook URL is stored in the Lambda environment variable `DISCORD_WEBHOOK_URL`. A failed delivery also starts the ten-minute pause.

## Device management

| MQTT topic | Purpose |
| --- | --- |
| `telemetry/sensor-c101-temp-01` | Periodic temperature readings |
| `events/sensor-c101-temp-01/button` | A debounced BOOT button event from GPIO0 |

The device is registered in the dashboard under sensor-c101-temp-01.

To change the interval, enter a value between 10 and 3600 seconds in the dashboard. The backend checks device ownership and updates state.desired.intervalSeconds in the device's Classic Shadow.

The ESP32 applies the interval and writes the value to state.reported.intervalSeconds. The dashboard displays both values so the user can see whether the change has been confirmed.

After reconnecting, the ESP32 waits for its subscription acknowledgements before requesting the saved Shadow.

The dashboard also shows a reporting status:
Status	Meaning
Online	A measurement was received within three expected measurement intervals
Offline	No measurement was received within that period
Unknown	No measurement is available


This status is based on received measurements rather than a verified MQTT connection..

## Security

- The device uses an X.509 certificate and private key over TLS. Its IoT policy allows its specific client ID and required MQTT topics.
- IAM roles grant each function and rule the permissions it needs. S3 public access is blocked.
- `AwsConfig.h`, private keys and the Discord webhook URL stay outside GitHub.
- The dashboard's demo read endpoint is public. Restricted access would require API authentication and authorization. CORS is configured for the dashboard origins.

## Run locally

1. Open `temperature_aws.ino` in Arduino IDE and select **ESP32-S3 Dev Module**.
2. Install ESP32MQTTClient, ArduinoJson and the DHT sensor library with its dependencies.
3. Create a local `AwsConfig.h` with your AWS endpoint, client ID, MQTT topic and certificates. Upload the sketch, configure Wi-Fi through the device setup flow and open Serial Monitor at **115200 baud**.

React dashboard
The Amplify backend must already be deployed. Download amplify_outputs.json from the correct Amplify branch's deployed backend resources and place it in webapp/.

Run the following from the repository root:
cd webapp
npm ci
npm run dev

Open the local address printed by Vite, sign in and register the existing device ID. The sensor must be publishing, and the IoT rules must target the deployed Lambda functions.

To check the frontend production build, run this inside webapp/:
npm run build

Amplify Hosting deploys the backend and builds the frontend using amplify.yml. The IoT routing rules are configured separately in AWS.
Earlier static dashboard
Set apiUrl in dashboard/index.html to your API Gateway URL ending in /measurements. Allow http://localhost:8000 in API Gateway CORS.

From the repository root:
cd dashboard
python3 -m http.server 8000 --bind 127.0.0.1

Open http://localhost:8000.
What I tested
Test	Result
Telemetry and React dashboard	Real readings reached IoT Core, were saved through Amplify Data and appeared in the dashboard
Authentication	A user could sign in and register the device
Device Shadow	The dashboard showed 120 seconds in both desired and reported state
Restart	The ESP32 restored its saved measurement interval
S3 archive	A downloaded JSON file contained a 25.3 °C reading
BOOT button	The MQTT test client received a button event
Discord alert	Both a manual Lambda test and live telemetry produced an alert
Alert pause	A second Lambda test returned Alert skipped: cooldown active
Build and deployment	The frontend built locally and the Amplify application was deployed


Test screenshots are available for the [S3 archive](images/s3-archive-test.png) and [alert pause](images/discord-cooldown.png).
Design choices
Storage. Amplify Data stores device records and temperature readings in DynamoDB. The dashboard presents up to 50 most recent readings from its loaded data. This display limit does not delete older records or guarantee that only 50 records are fetched. S3 archiving was tested separately, and automatic retention and archiving have not been implemented. At a larger scale, I would choose retention periods and storage classes based on how often data is needed, separating frequently accessed hot data from older warm and cold data.

Visualization. The dashboard uses Chart.js to display temperature changes over time. A table shows individual readings, while summary cards show the lowest, highest and average temperature for the displayed data. A green background, white cards and dark text give the interface a consistent appearance.

Scaling. At a 120-second interval, one sensor produces 720 readings per day. Ten sensors would produce 7,200. Supporting more rooms would require an ID, certificate and policy for each device, routing rules covering the additional devices, and a dashboard that supports multiple sensors. The current dashboard targets one home sensor. The alert table already applies the pause per device across Lambda invocations.

Costs and limitations. The alert table uses 1 provisioned read unit and 1 write unit, with auto scaling off. I set a 5 USD budget for notifications, but this is not a spending cap. Qualifying readings still invoke Lambda during the alert pause. The current alert checks temperatures above 25 °C; a lower-temperature alert remains a planned improvement. Further development would include reviewing sensor accuracy, missing readings, alert delivery retries and data retention.
Author
Sally Altaie
# Temperature Monitor

I built a home temperature monitor with an ESP32-S3 and a DHT11 sensor. A React dashboard shows the latest temperature and recent history. Temperatures above 25 °C trigger a Discord alert, and the measurement interval can be changed remotely through AWS Device Shadow.

## How it works

![Temperature Monitor architecture](docs/temp-monitor-architecture.svg)

The DHT11 connects to GPIO48 on the ESP32-S3. The ESP32 publishes JSON readings over Wi-Fi to AWS IoT Core using MQTT with TLS.

- **Temperature history.** An IoT rule adds a reception timestamp and invokes `graphqlIoTCoreTelemetry`. The function looks up the registered device and saves the reading with its owner through Amplify Data into DynamoDB.
- **Dashboard.** The React application uses Amplify Data and AWS AppSync to access the signed-in user's devices and readings. It displays the latest temperature, a chart, a measurement table, and the lowest, highest and average temperature from the displayed readings.
- **Device Shadow.** The dashboard invokes `updateDeviceShadow` to request a new measurement interval. An IoT rule forwards Shadow updates to `storeDeviceShadow`, which saves the desired and reported values for the dashboard.
- **Archive.** A separate IoT rule saves raw JSON messages in a private S3 bucket. I paused this rule after verifying that files were saved.
- **Alerts.** An IoT rule invokes `TemperatureDiscordAlert` when a reading exceeds 25 °C. The function uses DynamoDB to limit alert attempts to one per device every ten minutes, then sends a Discord message through a webhook. A new reading above the threshold is needed to trigger the next alert after the pause.

![Temperature alerts received in Discord](images/discord-alerts.png)

The React dashboard in `webapp/` uses Amplify Data tables. The earlier static dashboard in `dashboard/` uses API Gateway and a separate DynamoDB table.

The alert function is saved in `lambda/temperature_discord_alert.py`. Its webhook URL is stored in the Lambda environment variable `DISCORD_WEBHOOK_URL`. A failed delivery also starts the ten-minute pause.

## Device management

| MQTT topic | Purpose |
| --- | --- |
| `telemetry/sensor-c101-temp-01` | Periodic temperature readings |
| `events/sensor-c101-temp-01/button` | A debounced BOOT button event from GPIO0 |

The device is registered in the dashboard under `sensor-c101-temp-01`.

To change the interval, enter a value between **10 and 3600 seconds** in the dashboard. The backend checks device ownership and updates `state.desired.intervalSeconds` in the device's Classic Shadow.

The ESP32 applies the interval and writes the value to `state.reported.intervalSeconds`. The dashboard displays both values so the user can see whether the change has been confirmed.

After reconnecting, the ESP32 waits for its subscription acknowledgements before requesting the saved Shadow.

The dashboard also shows a reporting status:

| Status | Meaning |
| --- | --- |
| Online | A measurement was received within three expected measurement intervals |
| Offline | No measurement was received within that period |
| Unknown | No measurement is available |

This status is based on received measurements rather than a verified MQTT connection.

## Security

- The device uses an X.509 certificate and private key over TLS. Its IoT policy allows its specific client ID and required MQTT topics.
- The React dashboard uses Amazon Cognito for email sign-in.
- Amplify Data uses owner-based authorization to restrict access to device and telemetry records.
- The interval update function checks device ownership before updating the Shadow.
- IAM roles control the permissions available to functions and rules. S3 public access is blocked.
- `AwsConfig.h`, private keys and the Discord webhook URL stay outside GitHub.
- Generated configuration files such as `amplify_outputs.json` and `.amplify/` are excluded from Git.
- The earlier API Gateway demo read endpoint is public. The React application's Cognito sign-in does not protect that separate endpoint.

## Run locally

### ESP32

1. Open `temperature_aws.ino` in Arduino IDE and select **ESP32-S3 Dev Module**.
2. Install ESP32MQTTClient, ArduinoJson and the DHT sensor library with its dependencies.
3. Create a local `AwsConfig.h` with your AWS endpoint, client ID, MQTT topic and certificates.
4. Upload the sketch, configure Wi-Fi through the device setup flow and open Serial Monitor at **115200 baud**.

### React dashboard

The Amplify backend must already be deployed. Download `amplify_outputs.json` from the correct Amplify branch's deployed backend resources and place it in `webapp/`.

Run the following from the repository root:

```bash
cd webapp
npm ci
npm run dev
```

Open the local address printed by Vite, sign in and register the existing device ID. The sensor must be publishing, and the IoT rules must target the deployed Lambda functions.

To check the frontend production build, run this inside `webapp/`:

```bash
npm run build
```

Amplify Hosting deploys the backend and builds the frontend using `amplify.yml`. The IoT routing rules are configured separately in AWS.

### Earlier static dashboard

Set `apiUrl` in `dashboard/index.html` to your API Gateway URL ending in `/measurements`. Allow `http://localhost:8000` in API Gateway CORS.

From the repository root:

```bash
cd dashboard
python3 -m http.server 8000 --bind 127.0.0.1
```

Open [http://localhost:8000](http://localhost:8000).

## What I tested

| Test | Result |
| --- | --- |
| Telemetry and React dashboard | Real readings reached IoT Core, were saved through Amplify Data and appeared in the dashboard |
| Authentication | A user could sign in and register the device |
| Device Shadow | The dashboard showed 120 seconds in both desired and reported state |
| Restart | The ESP32 restored its saved measurement interval |
| S3 archive | A downloaded JSON file contained a 25.3 °C reading |
| BOOT button | The MQTT test client received a button event |
| Discord alert | Both a manual Lambda test and live telemetry produced an alert |
| Alert pause | A second Lambda test returned `Alert skipped: cooldown active` |
| Build and deployment | The frontend built locally and the Amplify application was deployed |

Test screenshots are available for the [S3 archive](images/s3-archive-test.png) and [alert pause](images/discord-cooldown.png).

## Design choices

**Storage.** Amplify Data stores device records and temperature readings in DynamoDB. The dashboard presents up to 50 most recent readings from its loaded data. This display limit does not delete older records or guarantee that only 50 records are fetched. S3 archiving was tested separately, and automatic retention and archiving have not been implemented. At a larger scale, I would choose retention periods and storage classes based on how often data is needed, separating frequently accessed hot data from older warm and cold data.

**Visualization.** The dashboard uses Chart.js to display temperature changes over time. A table shows individual readings, while summary cards show the lowest, highest and average temperature for the displayed data. A green background, white cards and dark text give the interface a consistent appearance.

**Scaling.** At a 120-second interval, one sensor produces 720 readings per day. Ten sensors would produce 7,200. Supporting more rooms would require an ID, certificate and policy for each device, routing rules covering the additional devices, and a dashboard that supports multiple sensors. The current dashboard targets one home sensor. The alert table already applies the pause per device across Lambda invocations.

**Costs and limitations.** The alert table uses 1 provisioned read unit and 1 write unit, with auto scaling off. I set a 5 USD budget for notifications, but this is not a spending cap. Qualifying readings still invoke Lambda during the alert pause. The current alert checks temperatures above 25 °C; a lower-temperature alert remains a planned improvement. Further development would include reviewing sensor accuracy, missing readings, alert delivery retries and data retention.

## Author

Sally Altaie