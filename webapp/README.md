# Temperature Monitor web application

React + TypeScript dashboard for the home temperature sensor.

## Local development

The AWS backend must already be deployed. Place the correct branch configuration in `amplify_outputs.json` in this directory.

```bash
npm ci
npm run dev
```

Sign in with the account that owns `sensor-c101-temp-01`.

## Build

```bash
npm run build
```

The frontend build does not deploy the AWS backend. See the [project README](../README.md) and [AWS rule setup](../docs/aws/iot-rules.md) for the complete system.
