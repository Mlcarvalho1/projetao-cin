# HydraSync TX — Schema de Soldagem (v0)

**Board:** Raspberry Pi Pico 2 W (RP2350)
**LoRa:** DX-LR22 (UART, 3.3 V)
**Sensor:** Sensor capacitivo de umidade de solo (saída analógica)

---

## Lista de Componentes

| Qtd | Componente              | Valor / Observação                        |
|-----|-------------------------|-------------------------------------------|
| 1   | Raspberry Pi Pico 2 W   | RP2350, header 2×20 já soldado            |
| 1   | DX-LR22                 | Módulo LoRa UART 3.3 V                    |
| 1   | Sensor capacitivo       | Saída 0–3.3 V (compatível com ADC do Pico)|
| 2   | Resistor 10 kΩ          | Pull-down para M0 e M1 do LoRa            |
| 1   | Capacitor 100 nF        | Cerâmico, desacoplamento VCC do LoRa      |
| 1   | Capacitor 10 µF         | Eletrolítico, bulk VCC do LoRa            |
| —   | Fio 24–28 AWG           | Conexões ponto-a-ponto                    |

> **Atenção:** se o sensor capacitivo for alimentado a 5 V, a saída analógica **deve** passar por um divisor de tensão (100 kΩ / 200 kΩ) antes do GP28 — o ADC do Pico suporta no máximo 3,3 V.

---

## Mapa de Pinos

### Pico 2 W → DX-LR22

| Pico (físico) | GP   | Direção | Pino LR22 | Notas                                     |
|:-------------:|:----:|:-------:|:---------:|-------------------------------------------|
| Pin 1         | GP0  | → TX    | RXD       | UART0 TX → RXD do módulo                 |
| Pin 2         | GP1  | ← RX    | TXD       | UART0 RX ← TXD do módulo                 |
| Pin 4         | GP2  | → OUT   | M0        | Controle de modo; pull-down 10 kΩ ao GND |
| Pin 5         | GP3  | → OUT   | M1        | Controle de modo; pull-down 10 kΩ ao GND |
| Pin 7         | GP4  | ← IN    | AUX       | Sinal busy/ready (HIGH=ocupado)           |
| 3V3 (Pin 36)  | —    | PWR     | VCC       | 3,3 V — adicione 100 nF + 10 µF ao GND   |
| GND (Pin 38)  | —    | GND     | GND       |                                           |

### Pico 2 W → Sensor Capacitivo

| Pico (físico) | GP   | Direção | Sensor  | Notas                    |
|:-------------:|:----:|:-------:|:-------:|--------------------------|
| Pin 34        | GP28 | ← ADC2  | AOUT    | Leitura analógica (ADC2) |
| 3V3 (Pin 36)  | —    | PWR     | VCC     | 3,3 V                    |
| GND (Pin 38)  | —    | GND     | GND     |                          |

---

## Rede de Resistores — M0 / M1

O DX-LR22 usa M0 e M1 para selecionar o modo de operação:

| M1 | M0 | Modo                              |
|:--:|:--:|-----------------------------------|
| 0  | 0  | **Normal** (transparente UART) ← padrão |
| 0  | 1  | WOR transmissão                   |
| 1  | 0  | WOR recepção                      |
| 1  | 1  | Sleep / configuração              |

**Esquema dos pull-downs:**

```
GP2 (Pin 4) ──────────────┬─── M0 (LR22)
                          │
                        [10 kΩ]
                          │
                         GND

GP3 (Pin 5) ──────────────┬─── M1 (LR22)
                          │
                        [10 kΩ]
                          │
                         GND
```

- Ambos com pull-down 10 kΩ → LOW em repouso = modo **Normal** por padrão.
- Pull-down garante nível definido mesmo se o GPIO ainda não foi inicializado (ex: durante boot).
- Para configurar o módulo via UART (mudar frequência, baud, potência), o firmware deve setar `M1=1, M0=1` antes de enviar os comandos de config, e restaurar `M1=0, M0=0` ao terminar.

---

## Diagrama de Fiação (ASCII)

```
┌──────────────────────────────────────────────────────────────────────────────┐
│                        RASPBERRY PI PICO 2 W                                 │
│                                                                               │
│  [GP0  / Pin 1 ] ──TX──────────────────────────────────── RXD ┐              │
│  [GP1  / Pin 2 ] ──RX──────────────────────────────────── TXD │              │
│  [GP2  / Pin 4 ] ──M0──────────────┬───────────────────── M0  │  DX-LR22     │
│                                   [10kΩ]                        │  LoRa        │
│  [GP3  / Pin 5 ] ──M1──────────────┼──┬──────────────────  M1  │              │
│                                    │ [10kΩ]                AUX ─┤              │
│  [GP4  / Pin 7 ] ──AUX─────────────┼──┼───────────────────┘    │              │
│                                    │  │                    VCC ─┤              │
│  [3V3  / Pin 36] ──PWR─────────────┼──┼──╔═══╗──╔════╗────┘   │              │
│                                    │  │  ║100n║  ║ 10µ║        └──────────────┘
│  [GND  / Pin 38] ──GND─────────────┴──┴──╚═══╝──╚════╝── GND
│
│  [GP28 / Pin 34] ──ADC──────────────────────────────── AOUT ┐
│  [3V3  / Pin 36] ──PWR──────────────────────────────── VCC  │ Sensor
│  [GND  / Pin 38] ──GND──────────────────────────────── GND  │ Capacitivo
│                                                              └─────────────
└──────────────────────────────────────────────────────────────────────────────┘
```

---

## Decoupling do DX-LR22

Monte **junto ao pino VCC do módulo**:

```
3V3 ───┬──────── VCC (LR22)
       │
      [100 nF]  ← cerâmico, o mais próximo possível do pino
       │
      [10 µF]   ← eletrolítico (polo + para cima)
       │
GND ───┴──────── GND (LR22)
```

---

## Resumo de Configuração no Firmware

Pinos já definidos em `pico-tx/src/config.h`:

```cpp
// UART LoRa
LORA_TX_PIN  = 0;   // GP0 → LR22 RXD
LORA_RX_PIN  = 1;   // GP1 ← LR22 TXD
LORA_AUX_PIN = 4;   // GP4 ← LR22 AUX

// ADC
SENSOR_PIN_S3 = 28; // GP28 = ADC2 (sensor)
BATTERY_PIN   = 29; // GP29 = ADC3 (VSYS÷3 interno)
```

> **GP2 (M0) e GP3 (M1)** ainda não estão no `config.h`. Adicionar como `LORA_M0_PIN = 2` e `LORA_M1_PIN = 3`, inicializados como saída LOW no boot — garante modo Normal por software além dos pull-downs de hardware.

---

## Checklist de Soldagem

- [ ] Soldar header 2×20 no Pico 2 W (se ainda não soldado)
- [ ] Soldar fio GP0 → RXD do LR22
- [ ] Soldar fio GP1 ← TXD do LR22
- [ ] Soldar resistor 10 kΩ entre M0 e GND (pull-down)
- [ ] Soldar fio GP2 → M0 do LR22 (sobre o pull-down)
- [ ] Soldar resistor 10 kΩ entre M1 e GND (pull-down)
- [ ] Soldar fio GP3 → M1 do LR22 (sobre o pull-down)
- [ ] Soldar fio GP4 ← AUX do LR22
- [ ] Soldar 100 nF cerâmico entre VCC e GND do LR22 (junto ao módulo)
- [ ] Soldar 10 µF eletrolítico entre VCC e GND do LR22 (junto ao módulo)
- [ ] Soldar fio 3V3 → VCC do LR22
- [ ] Soldar fio GND → GND do LR22
- [ ] Soldar fio GP28 ← AOUT do sensor capacitivo
- [ ] Soldar fio 3V3 → VCC do sensor
- [ ] Soldar fio GND → GND do sensor
- [ ] Verificar continuidade com multímetro antes de energizar
- [ ] Confirmar 3.3 V em VCC do LR22 com módulo energizado
- [ ] Verificar que AUX está LOW (módulo pronto) após boot
