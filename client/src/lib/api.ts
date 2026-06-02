export type Device = {
  device_id: string;
  crop: string;
  label: string;
  created_at: string;
};

export type DeviceWithLatest = Device & {
  last_humidity: number | null;
  last_temperature_c: number | null;
  last_soil_moisture_pct: number | null;
  last_soil_wet: number | null; // 0 | 1 from SQLite
  last_ts: string | null;
  last_received_at: string | null;
};

export type HealthResponse = {
  status: string;
  uptime: number;
  env: string;
  timestamp: string;
};

export type Reading = {
  id: number;
  device_id: string;
  humidity: number;
  temperature_c: number;
  soil_wet: boolean;
  soil_moisture_pct: number;
  ts: string;
  received_at: string;
};

export type DashboardResponse = {
  latest: Reading | null;
  recent: Reading[];
};

export type IrrigateResponse = {
  shouldIrrigate: boolean;
  confidence: number;
  reason: string;
  recommendation: {
    durationMin: number;
    windowStart: string | null;
    windowEnd: string | null;
  };
  nextCheckAt: string;
  meta: {
    soilPct: number;
    cropSoilMin: number;
    cropSoilMax: number;
    rainExpected: boolean;
    deviceId: string;
    crop: string;
  } | null;
};

async function getJson<T>(path: string): Promise<T> {
  const res = await fetch(path);
  if (!res.ok) {
    throw new Error(`Request to ${path} failed: ${res.status}`);
  }
  return res.json() as Promise<T>;
}

export function getHealth(): Promise<HealthResponse> {
  return getJson<HealthResponse>('/api/health');
}

export function getDashboard(hours = 12): Promise<DashboardResponse> {
  return getJson<DashboardResponse>(`/api/dashboard?hours=${hours}`);
}

export function getIrrigate(): Promise<IrrigateResponse> {
  return getJson<IrrigateResponse>('/api/irrigate');
}

export function getDevices(): Promise<DeviceWithLatest[]> {
  return getJson<DeviceWithLatest[]>('/api/devices');
}

export async function patchDeviceCrop(device_id: string, crop: string): Promise<Device> {
  const res = await fetch(`/api/devices/${encodeURIComponent(device_id)}/crop`, {
    method: 'PATCH',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ crop }),
  });
  if (!res.ok) throw new Error(`PATCH crop failed: ${res.status}`);
  return res.json() as Promise<Device>;
}

export async function patchDeviceLabel(device_id: string, label: string): Promise<Device> {
  const res = await fetch(`/api/devices/${encodeURIComponent(device_id)}/label`, {
    method: 'PATCH',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ label }),
  });
  if (!res.ok) throw new Error(`PATCH label failed: ${res.status}`);
  return res.json() as Promise<Device>;
}
