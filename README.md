# HydraSync

Sistema IoT de monitoramento de irrigação de baixo custo para o produtor de médio porte do Vale do São Francisco. Sensores capacitivos no solo enviam leituras via LoRa até um receptor com WiFi, que repassa para o ThingsBoard via MQTT. O produtor acompanha os dados pelo dashboard do ThingsBoard e recebe recomendações prescritivas de irrigação.

Projeto da disciplina **Projetão (CIn-UFPE)**. Conceito e contexto de mercado em [`/lps/index.html`](./lps/index.html).

## Arquitetura

```
Sensores ADC → Pico TX → LoRa 915 MHz → ESP32 RX → MQTT → ThingsBoard
```

O **Pico TX** (RP2040) lê sensores capacitivos de umidade do solo e transmite frames binários via módulo LoRa LR22 (UART). O **ESP32 RX** recebe os frames, valida o protocolo `hydrasync_proto` e publica no ThingsBoard via MQTT sobre WiFi.

Detalhes de arquitetura em [`docs/architecture.md`](./docs/architecture.md).

## Estrutura do repositório

```
.
├── hardware/
│   ├── firmware/
│   │   ├── pico-tx/     Firmware do nó de campo (Pico RP2040 + LoRa LR22)
│   │   ├── esp32-rx/    Firmware do receptor (ESP32 + WiFi + MQTT)
│   │   └── shared/      Biblioteca hydrasync_proto (protocolo de frame LoRa)
│   └── design/          Esquemas de fiação e fotos do protótipo
├── docs/
│   ├── decisions/       ADRs — histórico de decisões de arquitetura
│   ├── LoRa/            Manuais do módulo DX-LR22-900T22D
│   └── prototype.md     Notas do protótipo físico
└── lps/                 Landing page de apresentação (Quest 1–3)
```

## Firmware

**Pré-requisitos:** PlatformIO Core (`pip install platformio`).

### Pico TX (nó de campo)

```bash
cd hardware/firmware/pico-tx

# Compilar
pio run

# Gravar (Pico em modo BOOTSEL)
pio run -t upload

# Monitor serial
pio device monitor
```

Edite `hardware/firmware/pico-tx/src/config.h` para ajustar parâmetros de LoRa e intervalo de leitura.

### ESP32 RX (receptor)

```bash
cd hardware/firmware/esp32-rx

# Compilar
pio run

# Gravar
pio run -t upload

# Monitor serial
pio device monitor
```

Edite `hardware/firmware/esp32-rx/src/config.h` para configurar credenciais WiFi, endereço MQTT e token do ThingsBoard.

## Stack

| Camada | Tecnologia |
|---|---|
| Firmware | C++17, PlatformIO, Pico SDK / Arduino |
| Protocolo LoRa | Frame binário com CRC + HMAC (`hydrasync_proto`) |
| Conectividade | LoRa 915 MHz (LR22), MQTT sobre WiFi |
| Plataforma IoT | ThingsBoard (dashboards, alertas, histórico) |

## Documentação

- [`docs/architecture.md`](./docs/architecture.md) — visão geral da arquitetura
- [`docs/decisions/`](./docs/decisions/) — ADRs com histórico de decisões
- [`docs/LoRa/`](./docs/LoRa/) — manuais do módulo DX-LR22-900T22D
- [`hardware/design/tx-wiring.md`](./hardware/design/tx-wiring.md) — esquema de fiação do TX
