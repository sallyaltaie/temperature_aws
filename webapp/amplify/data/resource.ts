import {
  type ClientSchema,
  a,
  defineData,
} from '@aws-amplify/backend';

import { updateDeviceShadow } from '../functions/updateDeviceShadow/resource';
import { storeDeviceShadow } from '../functions/storeDeviceShadow/resource';
import { graphqlIoTCoreTelemetry } from '../functions/graphqlIoTCoreTelemetry/resource';

const schema = a
  .schema({
    Devices: a
      .model({
        deviceId: a.string().required(),
        owner: a.string().required(),
        status: a.string(),
        shadow_desired: a.json(),
        shadow_reported: a.json(),
      })
      .identifier(['deviceId'])
      .authorization((allow) => [allow.owner()]),

    Telemetry: a
      .model({
        deviceId: a.string().required(),
        receivedAt: a.float().required(),
        value: a.float().required(),
        unit: a.string().required(),
        owner: a.string().required(),
      })
      .authorization((allow) => [
        allow.owner().to(['read']),
      ]),

    UpdateDeviceShadow: a
      .mutation()
      .arguments({
        deviceId: a.string().required(),
        intervalSeconds: a.integer().required(),
      })
      .returns(a.string())
      .authorization((allow) => [allow.authenticated()])
      .handler(a.handler.function(updateDeviceShadow)),
  })
  .authorization((allow) => [
    allow.resource(updateDeviceShadow).to(['query']),
    allow.resource(storeDeviceShadow).to(['query', 'mutate']),
    allow.resource(graphqlIoTCoreTelemetry).to(['query', 'mutate']),
  ]);

export type Schema = ClientSchema<typeof schema>;

export const data = defineData({
  schema,
  authorizationModes: {
    defaultAuthorizationMode: 'userPool',
  },
});