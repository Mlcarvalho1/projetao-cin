# Arquitetura — HydraSync

> Substituímos o link UART original por **LoRa** (915 MHz, banda livre BR) para permitir que o nó de campo fique a centenas de metros do receptor sem cabo. Veja [ADR 0001](./decisions/0001-lora-em-vez-de-uart.md).

## Visão geral

Três camadas físicas: **Campo**, **Receptor**, **Servidor**.

```mermaid
flowchart LR
  subgraph Campo["Campo (alimentado por bateria + solar)"]
    S1[Sensor 1<br/>umidade ADC0]
    S2[Sensor 2<br/>umidade ADC1]
    S3[Sensor 3<br/>umidade ADC2]
    PTX[Pico TX<br/>lê ADC, normaliza,<br/>monta frame, envia LoRa]
    LR22TX[DX-LR22<br/>LoRa TX]
    S1 --> PTX
    S2 --> PTX
    S3 --> PTX
    PTX -- "UART 9600" --> LR22TX
  end

  subgraph Receptor["Receptor (energia AC, casa do produtor)"]
    LR22RX[DX-LR22<br/>LoRa RX]
    ESP[ESP32<br/>recebe frame via UART2<br/>valida CRC + HMAC<br/>HTTP POST via WiFi]
    LR22RX -- "UART 9600" --> ESP
  end

  subgraph Servidor["Servidor"]
    API[API REST<br/>POST /readings<br/>NestJS]
    DB[(SQLite<br/>tabela readings)]
    DASH[Dashboard<br/>React 19]
    WPP[Bot WhatsApp<br/>alertas prescritivos<br/>planejado]
    API --> DB
    DB --> DASH
    DB --> WPP
  end

  LR22TX -- "LoRa 915MHz<br/>SF7-SF10" --> LR22RX
  ESP -- "HTTP/HTTPS" --> API
```

> **Receptor:** o ESP32 substituiu o par Pico RX + Pico 2 W do design original. Ele recebe os frames do TX via LoRa (através do DX-LR22 ligado ao UART2), valida CRC + HMAC com a lib `hydrasync_proto`, converte o ADC bruto em porcentagem de umidade e faz o POST direto para a API usando o WiFi embutido. O ESP32 **não lê sensores** — todos os dados vêm no frame enviado pelo Pico TX.

> **MVP:** banco é SQLite (`hydrasync.db`) rodando local junto ao servidor.
> A migração para PostgreSQL está planejada para quando o sistema for para produção — veja [ADR 0002](./decisions/0002-sqlite-para-mvp.md).

## Protótipo v1 — pico-dht (Etapa 0)

Antes de implementar o link LoRa, um protótipo mais simples valida o contrato da API e os sensores físicos:

```mermaid
flowchart LR
  DHT[DHT11<br/>temp + umidade]
  SOIL[HW-080<br/>solo capacitivo]
  PICODHT[Pico<br/>pico-dht<br/>Arduino fw]
  LCD[LCD 16x2 I2C]
  API2[API REST<br/>POST /readings]

  DHT --> PICODHT
  SOIL --> PICODHT
  PICODHT --> LCD
  PICODHT -- "HTTP POST<br/>WiFi direto" --> API2
```

O `pico-dht` conecta direto ao WiFi (sem LoRa), envia `humidity`, `temperature_c`, `soil_wet`, `soil_moisture_pct` e `ts` a cada 30 s. Detalhes em [ADR 0007](./decisions/0007-prototipo-pico-dht.md).

## Fluxo da leitura (a cada 30 s)

1. **Pico TX** lê ADC dos sensores capacitivos (0–4095, 12-bit, oversampling ×8) e a tensão da bateria (GP29, VSYS/3).
2. Monta frame binário de 24 bytes: `device_id(8) | seq(2) | s1(2) | s2(2) | s3(2) | bat_mv(2) | hmac4(4) | crc16(2)`.
3. Assina com HMAC-SHA256 truncado (4 bytes) usando PSK pré-compartilhado por dispositivo.
4. Calcula CRC-16/CCITT-FALSE sobre `payload + hmac`.
5. Transmite os 24 bytes via UART para o **DX-LR22 TX** (modo transparente, M0/M1 = GND).
6. **DX-LR22 TX** irradia o frame em 915 MHz.
7. **DX-LR22 RX** recebe e repassa os bytes via UART2 para o **ESP32**.
8. **ESP32** lê exatamente 24 bytes, verifica CRC e HMAC (`frame_unpack`), descarta duplicatas por `(device_id, seq)`.
9. Converte ADC bruto → porcentagem de umidade do solo usando calibração `SOIL_DRY_RAW` / `SOIL_WET_RAW`.
10. `POST /readings` via WiFi com retry.
11. **API** valida payload (class-validator), persiste em SQLite, retorna `201`.
12. Dashboard atualiza a cada 30 s via polling; alerta WhatsApp se necessário (planejado).

Latência total alvo: ~1–2 s do envio LoRa até o `INSERT` no banco.

## Frame binário (24 bytes, little-endian)

| Offset | Tamanho | Campo | Descrição |
|---|---|---|---|
| 0 | 8 B | `device_id` | Serial único do RP2040/RP2350 |
| 8 | 2 B | `seq` | Contador sequencial (uint16 LE), persiste em flash |
| 10 | 2 B | `s1` | ADC sensor 1 (0–4095, pad 16-bit) |
| 12 | 2 B | `s2` | ADC sensor 2 |
| 14 | 2 B | `s3` | ADC sensor 3 |
| 16 | 2 B | `bat_mv` | Tensão da bateria em mV |
| 18 | 4 B | `hmac4` | HMAC-SHA256(payload[0..17], PSK) truncado |
| 22 | 2 B | `crc16` | CRC-16/CCITT-FALSE sobre bytes 0..21 |

Veja [ADR 0006](./decisions/0006-frame-binario-hmac-crc.md) para a justificativa do formato.

## Protocolos

| Trecho | Protocolo | Formato | Notas |
|---|---|---|---|
| Sensor → Pico TX | ADC analógico | int 0–4095 | 12-bit RP2040, oversampling ×8 |
| Pico TX → DX-LR22 TX | UART 9600 baud | Frame binário 24 B | M0/M1 = GND, modo transparente |
| DX-LR22 TX → DX-LR22 RX | **LoRa** 915 MHz | Frame binário 24 B | SF7 (~300 m) a SF10 (~2 km), 1 msg a cada 30 s |
| DX-LR22 RX → ESP32 | UART2 9600 baud | Frame binário 24 B | GPIO16/17, mesmo modo transparente |
| ESP32 → API | HTTP (MVP) / HTTPS (prod) | JSON | retry 3×, WiFi embutido |
| API → SQLite | in-process | SQL | `INSERT INTO readings (...)` via better-sqlite3 |

## Stack de software

| Camada | Tecnologia | Decisão |
|---|---|---|
| Firmware | C++17, PlatformIO, Pico SDK | [ADR 0003](./decisions/0003-cpp-platformio.md) |
| Backend | NestJS 11, TypeScript strict | [ADR 0004](./decisions/0004-nestjs-backend.md) |
| Frontend | React 19, Vite 8 | [ADR 0005](./decisions/0005-react-vite-frontend.md) |
| Banco MVP | SQLite + better-sqlite3 | [ADR 0002](./decisions/0002-sqlite-para-mvp.md) |

## Premissas e restrições

- **Frequência LoRa:** 915 MHz (faixa ISM livre no Brasil — Anatel Resolução 680).
- **Alcance esperado:** 300 m a 2 km dependendo de SF e linha de visão.
- **Energia do nó de campo:** bateria 18650 + painel solar pequeno. Pico TX dorme entre leituras.
- **Receptor:** ESP32 DevKit alimentado por USB/AC. Não lê sensores — só recebe frames do TX via LoRa.
- **Tamanho do frame:** 24 B, cabe em SF10 sem fragmentação (payload máximo ~51 B em SF10/BW125).
- **Segurança:** HMAC-SHA256 com PSK por dispositivo (gerado com `openssl rand -hex 32`). TLS verificado somente em produção.
- **Identificador:** `device_id` é o serial do RP2040/RP2350 (8 bytes únicos por chip).

## Fora do escopo do MVP

- Múltiplos receptores / mesh LoRa.
- Atuação automática (abertura/fechamento de válvula).
- Sincronização offline-first no dashboard.
- Migração para PostgreSQL (planejada para S2).
- Bot WhatsApp (planejado para S3+).
