import { Body, Controller, Get, Param, Patch } from '@nestjs/common';
import { DevicesService } from './devices.service';

@Controller('devices')
export class DevicesController {
  constructor(private readonly devices: DevicesService) {}

  @Get()
  findAll() {
    return this.devices.findAllWithLatest();
  }

  @Patch(':id/crop')
  updateCrop(@Param('id') id: string, @Body() body: { crop: string }) {
    return this.devices.updateCrop(id, body.crop);
  }

  @Patch(':id/label')
  updateLabel(@Param('id') id: string, @Body() body: { label: string }) {
    return this.devices.updateLabel(id, body.label);
  }
}
