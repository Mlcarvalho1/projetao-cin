export interface CropProfile {
  key: string;
  name: string;
  temp: { min: number; max: number };
  humidity: { min: number; max: number };
  soil: { min: number; max: number };
}

export const CROPS: Record<string, CropProfile> = {
  basil: {
    key: 'basil',
    name: 'Manjericão',
    temp: { min: 20, max: 30 },
    humidity: { min: 50, max: 80 },
    soil: { min: 40, max: 70 },
  },
  lettuce: {
    key: 'lettuce',
    name: 'Alface',
    temp: { min: 15, max: 25 },
    humidity: { min: 60, max: 90 },
    soil: { min: 50, max: 80 },
  },
  tomato: {
    key: 'tomato',
    name: 'Tomate',
    temp: { min: 18, max: 29 },
    humidity: { min: 60, max: 80 },
    soil: { min: 50, max: 75 },
  },
  pepper: {
    key: 'pepper',
    name: 'Pimentão',
    temp: { min: 20, max: 32 },
    humidity: { min: 50, max: 75 },
    soil: { min: 45, max: 70 },
  },
};

export function getCrop(key: string): CropProfile {
  return CROPS[key] ?? CROPS['basil']!;
}

export function inRange(value: number, range: { min: number; max: number }): 'ok' | 'low' | 'high' {
  if (value < range.min) return 'low';
  if (value > range.max) return 'high';
  return 'ok';
}
