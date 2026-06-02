import { Controller, Get, Query } from '@nestjs/common';
import { ReadingsService } from '../readings/readings.service';

@Controller('dashboard')
export class DashboardController {
  constructor(private readonly readings: ReadingsService) {}

  @Get()
  getDashboard(@Query('hours') hoursStr?: string) {
    const hours = Math.min(Math.max(Number(hoursStr) || 12, 1), 720);
    const latest = this.readings.latest();
    const recent = this.readings.inWindow(hours);

    return { latest: latest ?? null, recent };
  }
}
