import { Amplify } from 'aws-amplify';
import { generateClient } from 'aws-amplify/data';
import {
  getAmplifyDataClientConfig,
} from '@aws-amplify/backend/function/runtime';

import { env } from '$amplify/env/graphqlIoTCoreTelemetry';
import type { Schema } from '../../data/resource';

const { resourceConfig, libraryOptions } =
  await getAmplifyDataClientConfig(env);

Amplify.configure(resourceConfig, libraryOptions);

const client = generateClient<Schema>({
  authMode: 'iam',
});

type TelemetryEvent = {
  deviceId: string;
  receivedAt: number;
  value: number;
  unit: string;
};

export const handler = async (event: TelemetryEvent) => {
  // Accept telemetry only from the configured device.
  if (event.deviceId !== 'sensor-c101-temp-01') {
    throw new Error('Unknown device.');
  }

  if (
    typeof event.value !== 'number' ||
    !Number.isFinite(event.value) ||
    typeof event.receivedAt !== 'number' ||
    !Number.isFinite(event.receivedAt) ||
    event.receivedAt <= 0 ||
    event.unit !== '°C'
  ) {
    throw new Error('Invalid temperature measurement.');
  }

  // Read the owner from the registered device.
  const { data: device, errors: deviceErrors } =
    await client.models.Devices.get({
      deviceId: event.deviceId,
    });

  if (deviceErrors?.length || !device?.owner) {
    throw new Error('Device must be registered in the dashboard.');
  }

  // Save the reading through Amplify Data.
  const { data: measurement, errors: saveErrors } =
    await client.models.Telemetry.create({
      deviceId: event.deviceId,
      receivedAt: event.receivedAt,
      value: event.value,
      unit: event.unit,
      owner: device.owner,
    });

  if (saveErrors?.length || !measurement) {
    console.error('Could not save measurement:', saveErrors);
    throw new Error('Could not save temperature measurement.');
  }

  console.log('Temperature saved for:', event.deviceId);

  return { status: 'Temperature saved' };
};