import { defineFunction } from '@aws-amplify/backend';

export const updateDeviceShadow = defineFunction({
  name: 'updateDeviceShadow',
  entry: './handler.ts',
  timeoutSeconds: 10,
  environment: {
    IOT_DATA_ENDPOINT: 'a13uqan504k0ii-ats.iot.eu-central-1.amazonaws.com',
  },
});