import { useEffect, useState } from 'react';
import { Amplify } from 'aws-amplify';
import { generateClient } from 'aws-amplify/data';

import {
  Authenticator,
  Badge,
  Button,
  Card,
  SelectField,
  TextField,
} from '@aws-amplify/ui-react';

import {
  Chart as ChartJS,
  CategoryScale,
  LinearScale,
  PointElement,
  LineElement,
  Tooltip,
  Legend,
} from 'chart.js';

import type { ChartOptions } from 'chart.js';
import { Line } from 'react-chartjs-2';

import type { Schema } from '../amplify/data/resource';
import outputs from '../amplify_outputs.json';

import '@aws-amplify/ui-react/styles.css';
import './index.css';
import './App.css';

Amplify.configure(outputs);

ChartJS.register(
  CategoryScale,
  LinearScale,
  PointElement,
  LineElement,
  Tooltip,
  Legend,
);

const client = generateClient<Schema>({
  authMode: 'userPool',
});

const deviceId = 'sensor-c101-temp-01';

type Device = Schema['Devices']['type'];
type Measurement = Schema['Telemetry']['type'];

function readInterval(value: unknown): number | undefined {
  try {
    const shadow =
      typeof value === 'string' ? JSON.parse(value) : value;

    if (
      shadow !== null &&
      typeof shadow === 'object' &&
      'intervalSeconds' in shadow &&
      typeof shadow.intervalSeconds === 'number'
    ) {
      return shadow.intervalSeconds;
    }
  } catch {
    return undefined;
  }

  return undefined;
}

function errorMessage(error: unknown): string {
  return error instanceof Error
    ? error.message
    : 'Something went wrong. Please try again.';
}

function formatTemperature(value: number | undefined): string {
  return value === undefined ? '—' : `${value.toFixed(1)} °C`;
}

const chartOptions: ChartOptions<'line'> = {
  responsive: true,
  maintainAspectRatio: false,
  interaction: {
    mode: 'index',
    intersect: false,
  },
  plugins: {
    legend: {
      position: 'top',
    },
  },
  scales: {
    y: {
      title: {
        display: true,
        text: 'Temperature (°C)',
      },
    },
  },
};

function TemperatureDashboard({
  userId,
  signOut,
}: {
  userId: string;
  signOut: () => void;
}) {
  const [device, setDevice] = useState<Device | null>(null);
  const [measurements, setMeasurements] = useState<Measurement[]>([]);
  const [loading, setLoading] = useState(true);
  const [intervalInput, setIntervalInput] = useState('');
  const [selectedDevice, setSelectedDevice] = useState('all');
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState('');
  const [message, setMessage] = useState('');
  const [currentTime, setCurrentTime] = useState(Date.now());

  // Refresh the displayed status without extra API requests.
  useEffect(() => {
    const timer = window.setInterval(() => {
      setCurrentTime(Date.now());
    }, 10000);

    return () => window.clearInterval(timer);
  }, []);

  useEffect(() => {
    const subscription = client.models.Devices
      .observeQuery({
        filter: {
          deviceId: { eq: deviceId },
        },
      })
      .subscribe({
        next: ({ items, isSynced }) => {
          setDevice(items[0] ?? null);
          setLoading(!isSynced);
        },
        error: (subscriptionError: unknown) => {
          setError(errorMessage(subscriptionError));
          setLoading(false);
        },
      });

    return () => subscription.unsubscribe();
  }, []);

  const registeredDeviceId = device?.deviceId;

  useEffect(() => {
    if (!registeredDeviceId) {
      return;
    }

    const subscription = client.models.Telemetry
      .observeQuery({
        filter: {
          deviceId: { eq: registeredDeviceId },
        },
      })
      .subscribe({
        next: ({ items }) => {
          setMeasurements(
            [...items].sort(
              (first, second) =>
                first.receivedAt - second.receivedAt,
            ),
          );
        },
        error: (subscriptionError: unknown) => {
          setError(errorMessage(subscriptionError));
        },
      });

    return () => subscription.unsubscribe();
  }, [registeredDeviceId]);

  async function registerDevice() {
    setBusy(true);
    setError('');
    setMessage('');

    try {
      const { data, errors } =
        await client.models.Devices.create({
          deviceId,
          owner: userId,
        });

      if (errors?.length || !data) {
        throw new Error(
          errors?.[0]?.message ?? 'Could not register device.',
        );
      }

      setMessage('Device added to the dashboard.');
    } catch (registrationError) {
      setError(errorMessage(registrationError));
    } finally {
      setBusy(false);
    }
  }

  async function updateInterval() {
    const intervalSeconds = Number(intervalInput);

    if (
      !Number.isInteger(intervalSeconds) ||
      intervalSeconds < 10 ||
      intervalSeconds > 3600
    ) {
      setError('Enter a whole number between 10 and 3600.');
      return;
    }

    setBusy(true);
    setError('');
    setMessage('');

    try {
      const { data, errors } =
        await client.mutations.UpdateDeviceShadow({
          deviceId,
          intervalSeconds,
        });

      if (errors?.length || !data) {
        throw new Error(
          errors?.[0]?.message ?? 'Could not update interval.',
        );
      }

      setMessage(
        'Interval requested. Waiting for the device confirmation.',
      );

      setIntervalInput('');
    } catch (updateError) {
      setError(errorMessage(updateError));
    } finally {
      setBusy(false);
    }
  }

  const desired = readInterval(device?.shadow_desired);
  const reported = readInterval(device?.shadow_reported);

  const recentMeasurements = measurements
    .filter(
      (reading) =>
        selectedDevice === 'all' ||
        reading.deviceId === selectedDevice,
    )
    .slice(-50);

  const latest = recentMeasurements.at(-1);

  // Prefer the confirmed interval.
  // The firmware defaults to 60 seconds before receiving its shadow.
  const expectedIntervalSeconds = reported ?? desired ?? 60;
  const offlineAfterMs = expectedIntervalSeconds * 3 * 1000;

  const deviceStatus = !latest
    ? 'Unknown'
    : currentTime - latest.receivedAt > offlineAfterMs
      ? 'Offline'
      : 'Online';

  const temperatures = recentMeasurements.map(
    (reading) => reading.value,
  );

  const lowest = temperatures.length
    ? Math.min(...temperatures)
    : undefined;

  const highest = temperatures.length
    ? Math.max(...temperatures)
    : undefined;

  const average = temperatures.length
    ? temperatures.reduce((sum, value) => sum + value, 0) /
      temperatures.length
    : undefined;

  const tableMeasurements = [...recentMeasurements].reverse();

  const chartData = {
    labels: recentMeasurements.map((reading) =>
      new Date(reading.receivedAt).toLocaleTimeString('en-GB'),
    ),
    datasets: [
      {
        label: 'Temperature',
        data: recentMeasurements.map((reading) => reading.value),
        borderColor: '#286341',
        backgroundColor: '#286341',
        tension: 0.2,
        pointRadius: 3,
      },
    ],
  };

  return (
    <main className="teacher-dashboard">
      <header className="page-header">
        <div>
          <h1>Temperature Monitor</h1>
          <p>Temperature readings from my home.</p>
        </div>

        <Button onClick={signOut}>Sign out</Button>
      </header>

      <section className="device-form" aria-label="Add device">
        <TextField
          label="Device ID"
          value={deviceId}
          isReadOnly
          descriptiveText="Your existing AWS IoT device."
        />

        <SelectField label="Type" value="esp32" isDisabled>
          <option value="esp32">ESP32</option>
        </SelectField>

        <Button
          variation="primary"
          isFullWidth
          isLoading={busy && !device}
          isDisabled={loading || Boolean(device)}
          onClick={registerDevice}
        >
          {device ? 'Device added' : 'Add Device'}
        </Button>
      </section>

      {error && (
        <p className="notice notice-error" role="alert">
          {error}
        </p>
      )}

      {message && (
        <p className="notice notice-success" role="status">
          {message}
        </p>
      )}

      <section className="device-list" aria-label="Devices">
        {loading ? (
          <p>Loading device…</p>
        ) : device ? (
          <Card className="sensor-card" variation="outlined">
            <div className="status-row">
              <span>Status:</span>

              <Badge
                variation={
                  deviceStatus === 'Online'
                    ? 'success'
                    : deviceStatus === 'Offline'
                      ? 'error'
                      : undefined
                }
              >
                {deviceStatus}
              </Badge>
            </div>

            <p className="last-seen">
              Last seen:{' '}
              {latest
                ? new Date(latest.receivedAt).toLocaleString('en-GB')
                : 'Never'}
            </p>

            <p className="device-id">ID: {device.deviceId}</p>

            <TextField
              label="Send interval (seconds)"
              type="number"
              min={10}
              max={3600}
              step={1}
              descriptiveText="Between 10 and 3600 seconds."
              value={intervalInput}
              placeholder={String(desired ?? reported ?? 120)}
              onChange={(event) =>
                setIntervalInput(event.target.value)
              }
            />

            <p>
              Current:{' '}
              {reported !== undefined
                ? `${reported} seconds`
                : 'Waiting for confirmation'}
            </p>

            <p>
              Desired:{' '}
              {desired !== undefined
                ? `${desired} seconds`
                : 'Unknown'}
            </p>

            {desired !== undefined && desired !== reported && (
              <p className="pending">
                Waiting for the device to apply the interval.
              </p>
            )}

            <Button
              variation="primary"
              isFullWidth
              isLoading={busy}
              isDisabled={!intervalInput}
              onClick={updateInterval}
            >
              Apply interval
            </Button>
          </Card>
        ) : (
          <p>Add your device to start viewing measurements.</p>
        )}
      </section>

      <section className="telemetry-section">
        <h2>Telemetry</h2>

        <SelectField
          label="Select a device"
          value={selectedDevice}
          onChange={(event) =>
            setSelectedDevice(event.target.value)
          }
        >
          <option value="all">All</option>

          {device && (
            <option value={device.deviceId}>
              {device.deviceId}
            </option>
          )}
        </SelectField>

        <div className="reading-summary">
          <span>Latest temperature</span>
          <strong>{formatTemperature(latest?.value)}</strong>
        </div>

        <div className="temperature-chart">
          {recentMeasurements.length > 0 ? (
            <Line options={chartOptions} data={chartData} />
          ) : (
            <p className="empty-chart">
              No temperature data available yet.
            </p>
          )}
        </div>

        <p className="chart-caption">
          Showing {recentMeasurements.length} loaded readings, up to 50.
        </p>

        <div className="measurement-statistics">
          <div className="statistic">
            <span>Lowest</span>
            <strong>{formatTemperature(lowest)}</strong>
          </div>

          <div className="statistic">
            <span>Highest</span>
            <strong>{formatTemperature(highest)}</strong>
          </div>

          <div className="statistic">
            <span>Average</span>
            <strong>{formatTemperature(average)}</strong>
          </div>
        </div>

        <section className="measurement-history">
          <div className="history-heading">
            <h2>Measurement history</h2>
            <span>{recentMeasurements.length} readings</span>
          </div>

          <p>
            Newest reading first. Times are shown in your local time zone.
          </p>

          {tableMeasurements.length > 0 ? (
            <div className="history-table-container">
              <table className="history-table">
                <caption className="visually-hidden">
                  Loaded temperature measurements, newest first
                </caption>

                <thead>
                  <tr>
                    <th scope="col">Date</th>
                    <th scope="col">Time</th>
                    <th scope="col">Temperature</th>
                  </tr>
                </thead>

                <tbody>
                  {tableMeasurements.map((reading) => (
                    <tr key={reading.id}>
                      <td>
                        {new Date(reading.receivedAt).toLocaleDateString(
                          'en-GB',
                          {
                            day: '2-digit',
                            month: 'short',
                            year: 'numeric',
                          },
                        )}
                      </td>

                      <td>
                        {new Date(reading.receivedAt).toLocaleTimeString(
                          'en-GB',
                          {
                            hour: '2-digit',
                            minute: '2-digit',
                            second: '2-digit',
                          },
                        )}
                      </td>

                      <td>{formatTemperature(reading.value)}</td>
                    </tr>
                  ))}
                </tbody>
              </table>
            </div>
          ) : (
            <p>No measurements received yet.</p>
          )}
        </section>
      </section>
    </main>
  );
}

export default function App() {
  return (
    <Authenticator>
      {({ user, signOut }) =>
        user && signOut ? (
          <TemperatureDashboard
            key={user.userId}
            userId={user.userId}
            signOut={signOut}
          />
        ) : (
          <p>Loading account…</p>
        )
      }
    </Authenticator>
  );
}