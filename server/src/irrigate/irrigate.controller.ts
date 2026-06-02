import { Controller, Get } from '@nestjs/common';

import { getCropThresholds } from '../crops';
import { DevicesService } from '../devices/devices.service';
import { ReadingsService } from '../readings/readings.service';

// Default coordinates: Recife, PE — override via WEATHER_LAT / WEATHER_LON env vars
const DEFAULT_LAT = '-8.05';
const DEFAULT_LON = '-34.88';

@Controller('irrigate')
export class IrrigateController {
  constructor(
    private readonly readings: ReadingsService,
    private readonly devices: DevicesService,
  ) {}

  @Get()
  async getIrrigate() {
    const latest = this.readings.latest();
    if (!latest) {
      return {
        shouldIrrigate: false,
        confidence: 0,
        reason: 'Sem leituras disponíveis — aguardando dados do sensor.',
        recommendation: { durationMin: 0, windowStart: null, windowEnd: null },
        nextCheckAt: new Date(Date.now() + 30 * 60_000).toISOString(),
        meta: null,
      };
    }

    const device = this.devices.findById(latest.device_id);
    const crop = getCropThresholds(device?.crop ?? 'basil');
    const soilPct = latest.soil_moisture_pct;
    const isLow = soilPct < crop.soil.min;

    const rainExpected = await this.checkRainForecast();

    const shouldIrrigate = isLow && !rainExpected;

    let confidence = 0;
    if (isLow) {
      if (soilPct < crop.soil.min * 0.5)      confidence = 0.95;
      else if (soilPct < crop.soil.min * 0.75) confidence = 0.85;
      else                                      confidence = 0.70;
    }

    const deficit = Math.max(crop.soil.min - soilPct, 0);
    const durationMin = Math.min(Math.max(Math.round(deficit * 0.8), 5), 60);

    const now = new Date();
    const windowStart = new Date(now.getTime() + 60 * 60_000);
    const windowEnd   = new Date(windowStart.getTime() + durationMin * 60_000);

    let reason: string;
    if (!isLow) {
      reason = `Solo com ${soilPct}% de umidade — dentro do ideal para ${crop.name} (${crop.soil.min}–${crop.soil.max}%).`;
    } else if (rainExpected) {
      reason = `Solo com ${soilPct}% (abaixo do mínimo de ${crop.soil.min}% para ${crop.name}), mas chuva prevista nas próximas 6h.`;
    } else {
      reason = `Umidade do solo em ${soilPct}% — abaixo do mínimo de ${crop.soil.min}% para ${crop.name}. Irrigação recomendada.`;
    }

    return {
      shouldIrrigate,
      confidence,
      reason,
      recommendation: {
        durationMin: shouldIrrigate ? durationMin : 0,
        windowStart: shouldIrrigate ? windowStart.toISOString() : null,
        windowEnd:   shouldIrrigate ? windowEnd.toISOString()   : null,
      },
      nextCheckAt: new Date(now.getTime() + 6 * 3_600_000).toISOString(),
      meta: {
        soilPct,
        cropSoilMin: crop.soil.min,
        cropSoilMax: crop.soil.max,
        rainExpected,
        deviceId: latest.device_id,
        crop: device?.crop ?? 'basil',
      },
    };
  }

  private async checkRainForecast(): Promise<boolean> {
    try {
      const lat = process.env['WEATHER_LAT'] ?? DEFAULT_LAT;
      const lon = process.env['WEATHER_LON'] ?? DEFAULT_LON;
      const url =
        `https://api.open-meteo.com/v1/forecast` +
        `?latitude=${lat}&longitude=${lon}` +
        `&hourly=precipitation_probability&forecast_days=1&timezone=auto`;

      const res = await fetch(url, { signal: AbortSignal.timeout(3000) });
      if (!res.ok) return false;

      const data = (await res.json()) as {
        hourly: { time: string[]; precipitation_probability: number[] };
      };

      const hour = new Date().getHours();
      const next6h = data.hourly.precipitation_probability.slice(hour, hour + 6);
      const avg = next6h.reduce((a, b) => a + b, 0) / (next6h.length || 1);
      return avg > 60;
    } catch {
      return false;
    }
  }
}
