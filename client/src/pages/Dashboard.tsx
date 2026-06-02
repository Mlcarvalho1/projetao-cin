import { useCallback, useEffect, useRef, useState } from 'react';
import {
  CartesianGrid,
  Line,
  LineChart,
  ReferenceLine,
  ResponsiveContainer,
  Tooltip,
  XAxis,
  YAxis,
} from 'recharts';

import {
  type DashboardResponse,
  type DeviceWithLatest,
  type HealthResponse,
  type IrrigateResponse,
  type Reading,
  getDashboard,
  getDevices,
  getHealth,
  getIrrigate,
  patchDeviceCrop,
} from '../lib/api';
import { CROPS, type CropProfile, getCrop, inRange } from '../lib/crops';

const REFRESH_MS = 30_000;
const IRRIGATE_REFRESH_MS = 5 * 60_000; // 5 min

function usePolled<T>(fn: () => Promise<T>, intervalMs: number, resetKey?: unknown) {
  const [data, setData] = useState<T | null>(null);
  const [error, setError] = useState<string | null>(null);
  const [loading, setLoading] = useState(true);
  const [lastFetched, setLastFetched] = useState<Date | null>(null);
  const fnRef = useRef(fn);
  fnRef.current = fn;

  const fetch = useCallback(() => {
    fnRef
      .current()
      .then((d) => {
        setData(d);
        setError(null);
        setLastFetched(new Date());
      })
      .catch((e: unknown) =>
        setError(e instanceof Error ? e.message : 'Erro desconhecido'),
      )
      .finally(() => setLoading(false));
  }, []);

  useEffect(() => {
    setData(null);
    setLoading(true);
    fetch();
    const id = setInterval(fetch, intervalMs);
    return () => clearInterval(id);
  // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [fetch, intervalMs, resetKey]);

  return { data, error, loading, lastFetched, refresh: fetch };
}

function fmtDate(iso: string) {
  return new Date(iso).toLocaleString('pt-BR', {
    day: '2-digit',
    month: '2-digit',
    year: '2-digit',
    hour: '2-digit',
    minute: '2-digit',
    second: '2-digit',
  });
}

function fmtTime(iso: string) {
  return new Date(iso).toLocaleTimeString('pt-BR', {
    hour: '2-digit',
    minute: '2-digit',
  });
}

// ── Time range selector ───────────────────────────────────────────

const TIME_RANGES = [
  { label: '3h',  hours: 3 },
  { label: '6h',  hours: 6 },
  { label: '12h', hours: 12 },
  { label: '24h', hours: 24 },
  { label: '3d',  hours: 72 },
  { label: '7d',  hours: 168 },
  { label: '30d', hours: 720 },
] as const;

function TimeRangeSelector({ value, onChange }: { value: number; onChange: (h: number) => void }) {
  return (
    <div className="time-range-selector">
      {TIME_RANGES.map((r) => (
        <button
          key={r.hours}
          className={`time-range-btn${value === r.hours ? ' active' : ''}`}
          onClick={() => onChange(r.hours)}
        >
          {r.label}
        </button>
      ))}
    </div>
  );
}

// ── Crop selector ─────────────────────────────────────────────────

function CropSelector({ deviceId, currentCrop, onChanged }: {
  deviceId: string;
  currentCrop: string;
  onChanged: (crop: string) => void;
}) {
  const [saving, setSaving] = useState(false);

  async function handleChange(e: React.ChangeEvent<HTMLSelectElement>) {
    const crop = e.target.value;
    setSaving(true);
    try {
      await patchDeviceCrop(deviceId, crop);
      onChanged(crop);
    } finally {
      setSaving(false);
    }
  }

  return (
    <div className="crop-selector-wrap">
      <span className="crop-selector-label">Cultura</span>
      <select className="crop-select" value={currentCrop} onChange={handleChange} disabled={saving}>
        {Object.values(CROPS).map((c) => (
          <option key={c.key} value={c.key}>{c.name}</option>
        ))}
      </select>
      {saving && <span className="muted" style={{ fontSize: '0.78rem' }}>salvando…</span>}
    </div>
  );
}

// ── Crop thresholds panel ─────────────────────────────────────────

function CropThresholdsPanel({ crop }: { crop: CropProfile }) {
  return (
    <div className="crop-thresholds">
      <span className="crop-threshold-item">
        <span className="crop-threshold-label">Temp. ideal</span>
        {crop.temp.min}–{crop.temp.max} °C
      </span>
      <span className="crop-threshold-item">
        <span className="crop-threshold-label">Umidade do ar</span>
        {crop.humidity.min}–{crop.humidity.max} %
      </span>
      <span className="crop-threshold-item">
        <span className="crop-threshold-label">Umidade do solo</span>
        {crop.soil.min}–{crop.soil.max} %
      </span>
    </div>
  );
}

// ── Range badge ───────────────────────────────────────────────────

function RangeIndicator({ status }: { status: 'ok' | 'low' | 'high' }) {
  const label = status === 'ok' ? 'ideal' : status === 'low' ? 'baixo' : 'alto';
  return <span className={`range-badge range-${status}`}>{label}</span>;
}

// ── Metric card ───────────────────────────────────────────────────

function MetricCard({ label, value, unit, sub, color, rangeStatus }: {
  label: string;
  value: string | number;
  unit?: string;
  sub?: string;
  color?: string;
  rangeStatus?: 'ok' | 'low' | 'high';
}) {
  return (
    <div className="metric-card" style={color ? { borderTopColor: color } : {}}>
      <div className="metric-label-row">
        <span className="metric-label">{label}</span>
        {rangeStatus && <RangeIndicator status={rangeStatus} />}
      </div>
      <div className="metric-value">
        {value}
        {unit && <span className="metric-unit">{unit}</span>}
      </div>
      {sub && <div className="metric-sub">{sub}</div>}
    </div>
  );
}

// ── Latest reading panel ──────────────────────────────────────────

function LatestReadingPanel({ r, crop }: { r: Reading; crop: CropProfile }) {
  return (
    <>
      <div className="metrics-grid">
        <MetricCard
          label="Temperatura"
          value={r.temperature_c.toFixed(1)}
          unit="°C"
          color="var(--accent)"
          rangeStatus={inRange(r.temperature_c, crop.temp)}
        />
        <MetricCard
          label="Umidade do Ar"
          value={r.humidity.toFixed(1)}
          unit="%"
          color="var(--water)"
          rangeStatus={inRange(r.humidity, crop.humidity)}
        />
        <MetricCard
          label="Umidade do Solo"
          value={r.soil_moisture_pct}
          unit="%"
          color="var(--leaf)"
          rangeStatus={inRange(r.soil_moisture_pct, crop.soil)}
        />
        <MetricCard
          label="Solo"
          value={r.soil_wet ? 'Úmido' : 'Seco'}
          sub={r.soil_wet ? 'sensor ativo' : 'abaixo do limiar'}
          color={r.soil_wet ? 'var(--water-deep)' : 'var(--sand)'}
        />
      </div>
      <div className="reading-meta">
        <span className="muted">Dispositivo</span>
        <strong>{r.device_id}</strong>
        <span className="muted" style={{ marginLeft: '1.5rem' }}>Leitura do sensor</span>
        <strong>{fmtDate(r.ts)}</strong>
        <span className="muted" style={{ marginLeft: '1.5rem' }}>Recebido em</span>
        <strong>{fmtDate(r.received_at)}</strong>
      </div>
    </>
  );
}

// ── Generic sensor chart ──────────────────────────────────────────

function SensorLineChart({ rows, valueKey, label, unit, color, range, domain }: {
  rows: Reading[];
  valueKey: keyof Reading;
  label: string;
  unit: string;
  color: string;
  range: { min: number; max: number };
  domain: [number, number];
}) {
  const data = [...rows].reverse().map((r) => ({
    time: fmtTime(r.ts),
    value: r[valueKey] as number,
  }));

  return (
    <ResponsiveContainer width="100%" height={200}>
      <LineChart data={data} margin={{ top: 8, right: 16, left: 0, bottom: 0 }}>
        <CartesianGrid strokeDasharray="3 3" stroke="var(--smoke)" />
        <XAxis dataKey="time" tick={{ fontSize: 11, fill: 'var(--muted)' }} tickLine={false} />
        <YAxis
          domain={domain}
          tick={{ fontSize: 11, fill: 'var(--muted)' }}
          tickLine={false}
          axisLine={false}
          unit={unit}
        />
        <Tooltip
          contentStyle={{ fontSize: '0.82rem', borderColor: 'var(--smoke)' }}
          formatter={(v) => [`${v}${unit}`, label]}
        />
        <ReferenceLine
          y={range.min}
          stroke="var(--sand)"
          strokeDasharray="4 3"
          label={{ value: `mín ${range.min}${unit}`, fontSize: 10, fill: 'var(--clay)' }}
        />
        <ReferenceLine
          y={range.max}
          stroke={color}
          strokeDasharray="4 3"
          label={{ value: `máx ${range.max}${unit}`, fontSize: 10, fill: color }}
        />
        <Line
          type="monotone"
          dataKey="value"
          stroke={color}
          strokeWidth={2}
          dot={{ r: 3, fill: color }}
          activeDot={{ r: 5 }}
        />
      </LineChart>
    </ResponsiveContainer>
  );
}

// ── Irrigate card ─────────────────────────────────────────────────

function IrrigateCard({ data, loading }: { data: IrrigateResponse | null; loading: boolean }) {
  if (loading && !data) {
    return (
      <div className="card">
        <h2>Recomendação de Irrigação</h2>
        <div className="empty">Calculando…</div>
      </div>
    );
  }
  if (!data) return null;

  const { shouldIrrigate, confidence, reason, recommendation } = data;

  return (
    <div className={`card irrigate-card ${shouldIrrigate ? 'irrigate-yes' : 'irrigate-no'}`}>
      <div className="irrigate-header">
        <div>
          <h2>Recomendação de Irrigação</h2>
          <p className="irrigate-reason">{reason}</p>
        </div>
        <div className={`irrigate-badge ${shouldIrrigate ? 'irrigate-badge-yes' : 'irrigate-badge-no'}`}>
          {shouldIrrigate ? 'Irrigar' : 'OK'}
        </div>
      </div>
      {shouldIrrigate && (
        <div className="irrigate-details">
          <span>
            <span className="muted">Duração sugerida</span>{' '}
            <strong>{recommendation.durationMin} min</strong>
          </span>
          {recommendation.windowStart && (
            <span>
              <span className="muted">Janela</span>{' '}
              <strong>{fmtDate(recommendation.windowStart)}</strong>
            </span>
          )}
          <span>
            <span className="muted">Confiança</span>{' '}
            <strong>{(confidence * 100).toFixed(0)}%</strong>
          </span>
          {data.meta?.rainExpected === false && (
            <span className="muted">Sem previsão de chuva nas próximas 6h</span>
          )}
        </div>
      )}
      {!shouldIrrigate && data.meta?.rainExpected && (
        <div className="irrigate-details">
          <span className="muted">Chuva prevista nas próximas 6h — irrigação desnecessária.</span>
        </div>
      )}
    </div>
  );
}

// ── Readings table ────────────────────────────────────────────────

const PAGE_SIZE = 50;

function ReadingsTable({ rows }: { rows: Reading[] }) {
  const [page, setPage] = useState(0);

  useEffect(() => { setPage(0); }, [rows]);

  if (rows.length === 0) {
    return <div className="empty">Nenhuma leitura disponível. Aguardando dados do sensor…</div>;
  }

  const totalPages = Math.ceil(rows.length / PAGE_SIZE);
  const start = page * PAGE_SIZE;
  const pageRows = rows.slice(start, start + PAGE_SIZE);

  return (
    <>
      <div className="table-wrap">
        <table className="readings-table">
          <thead>
            <tr>
              <th>#</th>
              <th>Dispositivo</th>
              <th>Temp (°C)</th>
              <th>Umidade (%)</th>
              <th>Solo (%)</th>
              <th>Solo</th>
              <th>Timestamp</th>
            </tr>
          </thead>
          <tbody>
            {pageRows.map((r) => (
              <tr key={r.id}>
                <td className="muted">{r.id}</td>
                <td><code>{r.device_id}</code></td>
                <td>{r.temperature_c.toFixed(1)}</td>
                <td>{r.humidity.toFixed(1)}</td>
                <td>
                  <div className="moisture-bar-wrap">
                    <div className="moisture-bar" style={{ width: `${r.soil_moisture_pct}%` }} />
                    <span>{r.soil_moisture_pct}%</span>
                  </div>
                </td>
                <td>
                  <span className={`badge ${r.soil_wet ? 'badge-wet' : 'badge-dry'}`}>
                    {r.soil_wet ? 'Úmido' : 'Seco'}
                  </span>
                </td>
                <td className="muted">{fmtDate(r.ts)}</td>
              </tr>
            ))}
          </tbody>
        </table>
      </div>
      {totalPages > 1 && (
        <div className="pagination">
          <button
            className="pagination-btn"
            onClick={() => setPage((p) => p - 1)}
            disabled={page === 0}
          >
            ← Anterior
          </button>
          <span className="pagination-info">
            {start + 1}–{Math.min(start + PAGE_SIZE, rows.length)} de {rows.length}
          </span>
          <button
            className="pagination-btn"
            onClick={() => setPage((p) => p + 1)}
            disabled={page >= totalPages - 1}
          >
            Próxima →
          </button>
        </div>
      )}
    </>
  );
}

// ── Health badge ──────────────────────────────────────────────────

function HealthBadge({ h }: { h: HealthResponse }) {
  return (
    <span className="health-badge">
      <span className="status-dot status-ok" />
      {h.status} · uptime {h.uptime.toFixed(0)}s · {h.env}
    </span>
  );
}

// ── Dashboard ─────────────────────────────────────────────────────

export function Dashboard() {
  const [hours, setHours] = useState(12);
  const health   = usePolled<HealthResponse>(getHealth, REFRESH_MS);
  const dashboard = usePolled<DashboardResponse>(() => getDashboard(hours), REFRESH_MS, hours);
  const irrigate  = usePolled<IrrigateResponse>(getIrrigate, IRRIGATE_REFRESH_MS);

  const [devices, setDevices] = useState<DeviceWithLatest[]>([]);

  useEffect(() => {
    getDevices().then(setDevices).catch(() => {});
  }, []);

  useEffect(() => {
    if (dashboard.lastFetched) {
      getDevices().then(setDevices).catch(() => {});
    }
  }, [dashboard.lastFetched]);

  const latestDeviceId = dashboard.data?.latest?.device_id;
  const activeDevice = devices.find((d) => d.device_id === latestDeviceId);
  const crop = getCrop(activeDevice?.crop ?? 'basil');

  function handleCropChanged(newCrop: string) {
    setDevices((prev) =>
      prev.map((d) => d.device_id === latestDeviceId ? { ...d, crop: newCrop } : d),
    );
  }

  const hasData = !!(dashboard.data && dashboard.data.recent.length > 0);
  const recent = dashboard.data?.recent ?? [];
  const rangeLabel = TIME_RANGES.find((r) => r.hours === hours)?.label ?? `${hours}h`;

  return (
    <div className="container">
      <div className="dash-header">
        <div>
          <h1>AquaSense</h1>
          <p className="muted" style={{ marginTop: '0.25rem' }}>
            Monitoramento em tempo real do solo e ambiente
          </p>
        </div>
        <div className="dash-header-right">
          {health.data && <HealthBadge h={health.data} />}
          {dashboard.lastFetched && (
            <button className="btn-refresh" onClick={dashboard.refresh}>↻ Atualizar</button>
          )}
        </div>
      </div>

      {dashboard.error && (
        <div className="alert-banner alert-error">
          <span className="status-dot status-err" />
          Falha ao carregar dados: {dashboard.error}
        </div>
      )}
      {dashboard.loading && !dashboard.data && (
        <div className="alert-banner">
          <span className="status-dot status-loading" />
          Carregando leituras…
        </div>
      )}

      {/* Irrigação */}
      <IrrigateCard data={irrigate.data} loading={irrigate.loading} />

      {/* Última leitura */}
      <div className="card">
        <div className="card-header-row">
          <h2>Última Leitura</h2>
          {latestDeviceId && (
            <CropSelector
              deviceId={latestDeviceId}
              currentCrop={activeDevice?.crop ?? 'basil'}
              onChanged={handleCropChanged}
            />
          )}
        </div>
        {!dashboard.data?.latest ? (
          <div className="empty">
            Nenhuma leitura ainda. Aguardando o primeiro envio do sensor.
          </div>
        ) : (
          <>
            <CropThresholdsPanel crop={crop} />
            <LatestReadingPanel r={dashboard.data.latest} crop={crop} />
          </>
        )}
      </div>

      {/* Gráficos */}
      {hasData && (
        <>
          <div className="card">
            <div className="card-header-row">
              <h2>Umidade do Solo</h2>
              <TimeRangeSelector value={hours} onChange={setHours} />
            </div>
            <SensorLineChart
              rows={recent}
              valueKey="soil_moisture_pct"
              label="Umidade do solo"
              unit="%"
              color="var(--leaf)"
              range={crop.soil}
              domain={[0, 100]}
            />
            {recent.length === 0 && (
              <div className="empty" style={{ marginTop: '0.75rem' }}>
                Nenhuma leitura nas últimas {rangeLabel}.
              </div>
            )}
          </div>

          <div className="charts-row">
            <div className="card">
              <h2>Temperatura</h2>
              <SensorLineChart
                rows={recent}
                valueKey="temperature_c"
                label="Temperatura"
                unit="°C"
                color="var(--accent)"
                range={crop.temp}
                domain={[0, 50]}
              />
            </div>
            <div className="card">
              <h2>Umidade do Ar</h2>
              <SensorLineChart
                rows={recent}
                valueKey="humidity"
                label="Umidade do ar"
                unit="%"
                color="var(--water)"
                range={crop.humidity}
                domain={[0, 100]}
              />
            </div>
          </div>
        </>
      )}

      {/* Histórico */}
      <div className="card">
        <div className="card-header-row">
          <h2>Histórico de Leituras</h2>
          {dashboard.lastFetched && (
            <span className="muted" style={{ fontSize: '0.8rem' }}>
              Atualizado em {fmtDate(dashboard.lastFetched.toISOString())} · a cada 30s
            </span>
          )}
        </div>
        {dashboard.loading && !dashboard.data ? (
          <div className="empty">Carregando…</div>
        ) : (
          <ReadingsTable rows={recent} />
        )}
      </div>
    </div>
  );
}
