import { Amplify } from 'aws-amplify';
import { generateClient } from 'aws-amplify/data';
import {
  getAmplifyDataClientConfig,
} from '@aws-amplify/backend/function/runtime';

import { env } from '$amplify/env/storeDeviceShadow';
import type { Schema } from '../../data/resource';

const { resourceConfig, libraryOptions } =
  await getAmplifyDataClientConfig(env);

Amplify.configure(resourceConfig, libraryOptions);

const client = generateClient<Schema>({
  authMode: 'iam',
});

type ShadowEvent = {
  deviceId: string;
  shadow_desired?: Record<string, unknown>;
  shadow_reported?: Record<string, unknown>;
};

export const handler = async (event: ShadowEvent) => {
  if (event.deviceId !== 'sensor-c101-temp-01') {
    throw new Error('Unknown device.');
  }

  const { data: device, errors: readErrors } =
    await client.models.Devices.get({
      deviceId: event.deviceId,
    });

  if (readErrors?.length || !device) {
    throw new Error('Could not find the registered device.');
  }

  const { errors: updateErrors } =
    await client.models.Devices.update({
      deviceId: event.deviceId,
      shadow_desired: JSON.stringify(
        event.shadow_desired ?? {},
      ),
      shadow_reported: JSON.stringify(
        event.shadow_reported ?? {},
      ),
    });

  if (updateErrors?.length) {
    throw new Error('Could not save the shadow.');
  }

  console.log('Shadow saved for:', event.deviceId);

  return { status: 'Shadow saved' };
};