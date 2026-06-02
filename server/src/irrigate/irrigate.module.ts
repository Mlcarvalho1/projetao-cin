import { Module } from '@nestjs/common';

import { DevicesModule } from '../devices/devices.module';
import { ReadingsModule } from '../readings/readings.module';
import { IrrigateController } from './irrigate.controller';

@Module({
  imports: [ReadingsModule, DevicesModule],
  controllers: [IrrigateController],
})
export class IrrigateModule {}
