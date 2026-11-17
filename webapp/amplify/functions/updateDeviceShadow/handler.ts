import { Amplify } from 'aws-amplify';
import { generateClient } from 'aws-amplify/data';
import {
  getAmplifyDataClientConfig,
} from '@aws-amplify/backend/function/runtime';
import {
  IoTDataPlaneClient,
  UpdateThingShadowCommand,
} from '@aws-sdk/client-iot-data-plane';

import { env } from '$amplify/env/updateDeviceShadow';
import type { Schema } from '../../data/resource';

const { resourceConfig, libraryOptions } =
  await getAmplifyDataClientConfig(env);

Amplify.configure(resourceConfig, libraryOptions);

const client = generateClient<Schema>({
  authMode: 'iam',
});

export const handler:
  Schema['UpdateDeviceShadow']['functionHandler'] =
  async (event) => {
    const { deviceId, intervalSeconds } = event.arguments;

    if (
      !Number.isInteger(intervalSeconds) ||
      intervalSeconds < 10 ||
      intervalSeconds > 3600
    ) {
      throw new Error(
        'Interval must be between 10 and 3600 seconds.',
      );
    }

    const userId =
      event.identity && 'sub' in event.identity
        ? event.identity.sub
        : undefined;

    if (!userId) {
      throw new Error('Sign-in is required.');
    }

    const { data: device, errors } =
      await client.models.Devices.get({ deviceId });

    if (errors?.length || !device || device.owner !== userId) {
      throw new Error('You do not own this device.');
    }

    const endpoint = env.IOT_DATA_ENDPOINT;

    if (!endpoint) {
      throw new Error('IoT endpoint is not configured.');
    }

    const iotClient = new IoTDataPlaneClient({
      endpoint: `https://${endpoint}`,
    });

    await iotClient.send(
      new UpdateThingShadowCommand({
        thingName: deviceId,
        payload: Buffer.from(
          JSON.stringify({
            state: {
              desired: {
                intervalSeconds,
              },
            },
          }),
        ),
      }),
    );

    return 'Interval update requested.';
  }; 