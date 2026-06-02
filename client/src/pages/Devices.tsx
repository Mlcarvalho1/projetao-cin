import { useEffect, useRef, useState } from 'react';
import {
  type DeviceWithLatest,
  getDevices,
  patchDeviceCrop,
  patchDeviceLabel,
} from '../lib/api';
import { CROPS, getCrop } from '../lib/crops';

function fmtDate(iso: string) {
  return new Date(iso).toLocaleString('pt-BR', {
    day: '2-digit',
    month: '2-digit',
    year: '2-digit',
    hour: '2-digit',
    minute: '2-digit',
  });
}

function LabelEditor({
  deviceId,
  initial,
  onSaved,
}: {
  deviceId: string;
  initial: string;
  onSaved: (label: string) => void;
}) {
  const [editing, setEditing] = useState(false);
  const [value, setValue] = useState(initial);
  const [saving, setSaving] = useState(false);
  const inputRef = useRef<HTMLInputElement>(null);

  useEffect(() => {
    if (editing) inputRef.current?.focus();
  }, [editing]);

  async function save() {
    if (value === initial) { setEditing(false); return; }
    setSaving(true);
    try {
      await patchDeviceLabel(deviceId, value);
      onSaved(value);
    } finally {
      setSaving(false);
      setEditing(false);
    }
  }

  if (editing) {
    return (
      <div className="label-edit-row">
        <input
          ref={inputRef}
          className="label-input"
          value={value}
          onChange={(e) => setValue(e.target.value)}
          onKeyDown={(e) => {
            if (e.key === 'Enter') void save();
            if (e.key === 'Escape') { setValue(initial); setEditing(false); }
          }}
          onBlur={() => void save()}
          disabled={saving}
          maxLength={60}
        />
        {saving && <span className="muted" style={{ fontSize: '0.78rem' }}>salvando…</span>}
      </div>
    );
  }

  return (
    <button className="label-display" onClick={() => setEditing(true)} title="Clique para renomear">
      {value || <span className="muted">{deviceId}</span>}
      <span className="label-edit-icon">✎</span>
    </button>
  );
}

function DeviceCard({ device, onUpdated }: { device: DeviceWithLatest; onUpdated: (d: DeviceWithLatest) => void }) {
  const crop = getCrop(device.crop);
  const hasReading = device.last_received_at !== null;

  async function handleCropChange(e: React.ChangeEvent<HTMLSelectElement>) {
    const newCrop = e.target.value;
    await patchDeviceCrop(device.device_id, newCrop);
    onUpdated({ ...device, crop: newCrop });
  }

  return (
    <div className="device-card">
      <div className="device-card-header">
        <div>
          <LabelEditor
            deviceId={device.device_id}
            initial={device.label}
            onSaved={(label) => onUpdated({ ...device, label })}
          />
          <code className="device-id-badge">{device.device_id}</code>
        </div>
        <div className="crop-selector-wrap">
          <span className="crop-selector-label">Cultura</span>
          <select className="crop-select" value={device.crop} onChange={handleCropChange}>
            {Object.values(CROPS).map((c) => (
              <option key={c.key} value={c.key}>{c.name}</option>
            ))}
          </select>
        </div>
      </div>

      {hasReading ? (
        <div className="device-readings">
          <div className="device-reading-item">
            <span className="device-reading-label">Temperatura</span>
            <strong>{device.last_temperature_c?.toFixed(1)} °C</strong>
          </div>
          <div className="device-reading-item">
            <span className="device-reading-label">Umidade do Ar</span>
            <strong>{device.last_humidity?.toFixed(1)} %</strong>
          </div>
          <div className="device-reading-item">
            <span className="device-reading-label">Umidade do Solo</span>
            <strong>{device.last_soil_moisture_pct} %</strong>
          </div>
          <div className="device-reading-item">
            <span className="device-reading-label">Solo</span>
            <span className={`badge ${device.last_soil_wet ? 'badge-wet' : 'badge-dry'}`}>
              {device.last_soil_wet ? 'Úmido' : 'Seco'}
            </span>
          </div>
        </div>
      ) : (
        <div className="empty" style={{ padding: '1rem', marginTop: '0.5rem' }}>
          Nenhuma leitura recebida ainda.
        </div>
      )}

      <div className="device-card-footer">
        <span className="muted">
          Cultura: <strong style={{ color: 'var(--text)' }}>{crop.name}</strong>
          {' · '}Solo ideal: {crop.soil.min}–{crop.soil.max}%
        </span>
        {device.last_received_at && (
          <span className="muted">Última leitura: {fmtDate(device.last_received_at)}</span>
        )}
        <span className="muted">Registrado em: {fmtDate(device.created_at)}</span>
      </div>
    </div>
  );
}

export function Devices() {
  const [devices, setDevices] = useState<DeviceWithLatest[]>([]);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState<string | null>(null);

  useEffect(() => {
    getDevices()
      .then(setDevices)
      .catch((e: unknown) => setError(e instanceof Error ? e.message : 'Erro desconhecido'))
      .finally(() => setLoading(false));
  }, []);

  function handleUpdated(updated: DeviceWithLatest) {
    setDevices((prev) => prev.map((d) => (d.device_id === updated.device_id ? updated : d)));
  }

  return (
    <div className="container">
      <div className="dash-header">
        <div>
          <h1>Dispositivos</h1>
          <p className="muted" style={{ marginTop: '0.25rem' }}>
            Sensores cadastrados e suas culturas associadas
          </p>
        </div>
        {!loading && (
          <span className="health-badge">
            {devices.length} sensor{devices.length !== 1 ? 'es' : ''}
          </span>
        )}
      </div>

      {error && (
        <div className="alert-banner alert-error">Falha ao carregar dispositivos: {error}</div>
      )}

      {loading && (
        <div className="alert-banner">
          <span className="status-dot status-loading" />
          Carregando dispositivos…
        </div>
      )}

      {!loading && devices.length === 0 && !error && (
        <div className="empty">
          Nenhum dispositivo registrado ainda. O primeiro sensor se registra automaticamente ao enviar dados.
        </div>
      )}

      <div className="devices-list">
        {devices.map((d) => (
          <DeviceCard key={d.device_id} device={d} onUpdated={handleUpdated} />
        ))}
      </div>
    </div>
  );
}
