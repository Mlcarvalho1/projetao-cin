import { Injectable } from '@nestjs/common';
import { DatabaseService } from '../database/database.service';

export interface Device {
  device_id: string;
  crop: string;
  label: string;
  created_at: string;
}

export interface DeviceWithLatest extends Device {
  last_humidity: number | null;
  last_temperature_c: number | null;
  last_soil_moisture_pct: number | null;
  last_soil_wet: number | null;
  last_ts: string | null;
  last_received_at: string | null;
}

@Injectable()
export class DevicesService {
  constructor(private readonly db: DatabaseService) {}

  upsert(device_id: string): void {
    this.db.instance
      .prepare(
        `INSERT INTO devices (device_id, crop, label, created_at)
         VALUES (@device_id, 'basil', '', @created_at)
         ON CONFLICT(device_id) DO NOTHING`,
      )
      .run({ device_id, created_at: new Date().toISOString() });
  }

  findAll(): Device[] {
    return this.db.instance
      .prepare('SELECT * FROM devices ORDER BY created_at ASC')
      .all() as Device[];
  }

  findAllWithLatest(): DeviceWithLatest[] {
    return this.db.instance
      .prepare(
        `SELECT
           d.device_id, d.crop, d.label, d.created_at,
           r.humidity        AS last_humidity,
           r.temperature_c   AS last_temperature_c,
           r.soil_moisture_pct AS last_soil_moisture_pct,
           r.soil_wet        AS last_soil_wet,
           r.ts              AS last_ts,
           r.received_at     AS last_received_at
         FROM devices d
         LEFT JOIN readings r ON r.id = (
           SELECT id FROM readings WHERE device_id = d.device_id ORDER BY id DESC LIMIT 1
         )
         ORDER BY d.created_at ASC`,
      )
      .all() as DeviceWithLatest[];
  }

  findById(device_id: string): Device | undefined {
    return this.db.instance
      .prepare('SELECT * FROM devices WHERE device_id = ?')
      .get(device_id) as Device | undefined;
  }

  updateCrop(device_id: string, crop: string): Device | undefined {
    this.db.instance
      .prepare('UPDATE devices SET crop = ? WHERE device_id = ?')
      .run(crop, device_id);
    return this.findById(device_id);
  }

  updateLabel(device_id: string, label: string): Device | undefined {
    this.db.instance
      .prepare('UPDATE devices SET label = ? WHERE device_id = ?')
      .run(label, device_id);
    return this.findById(device_id);
  }
}
