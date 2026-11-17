import { defineBackend } from '@aws-amplify/backend';
import { Stack } from 'aws-cdk-lib';
import { PolicyStatement } from 'aws-cdk-lib/aws-iam';

import { auth } from './auth/resource';
import { data } from './data/resource';
import { updateDeviceShadow } from './functions/updateDeviceShadow/resource';
import { storeDeviceShadow } from './functions/storeDeviceShadow/resource';
import { graphqlIoTCoreTelemetry } from './functions/graphqlIoTCoreTelemetry/resource';

const backend = defineBackend({
  auth,
  data,
  updateDeviceShadow,
  storeDeviceShadow,
  graphqlIoTCoreTelemetry,
});

const shadowFunction =
  backend.updateDeviceShadow.resources.lambda;

const stack = Stack.of(shadowFunction);

// Allow shadow updates only for this device.
shadowFunction.addToRolePolicy(
  new PolicyStatement({
    actions: ['iot:UpdateThingShadow'],
    resources: [
      `arn:aws:iot:${stack.region}:${stack.account}:thing/sensor-c101-temp-01`,
    ],
  }),
);