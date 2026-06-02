# HydraSync — Conceito e Arquitetura

## O problema

Pequenos e médios produtores do Vale do São Francisco irrigam por estimativa: abrem a válvula por tempo fixo, independentemente da umidade real do solo. O resultado é desperdício de água e energia — ou estresse hídrico por falta de irrigação. A causa raiz é simples: **não há dados**. Medir o solo exige sensores, e sensores exigem infraestrutura que até agora era cara e complexa demais para quem produz em 5–30 hectares.

O HydraSync resolve isso com um sistema IoT de baixo custo que entrega ao produtor uma informação direta: _"sua lavoura precisa de X mm de água agora"_.

---

## Visão do produto

O sistema tem três papéis:

1. **Monitorar** — sensores no solo coletam umidade e temperatura continuamente.
2. **Comunicar** — os dados chegam até a internet sem cabo e sem WiFi na lavoura.
3. **Recomendar** — o produtor recebe alertas prescritivos via WhatsApp com hora e quantidade de irrigação.

O fluxo completo:

```
Sensores no solo
      ↓
  Pico TX (campo, bateria+solar)
      ↓ LoRa 915 MHz
  Pico RX (casa do produtor, tomada)
      ↓ WiFi → HTTPS
  API REST (NestJS)
      ↓
  SQLite → Dashboard web + Bot WhatsApp
```

---

## Arquitetura em três camadas

### Camada 1 — Campo (sem fio, autônomo)

O **nó de campo** é um Raspberry Pi Pico 2 W (RP2350) alimentado por bateria 18650 + painel solar de 5 W. Ele:

- Lê até 3 sensores capacitivos de umidade do solo via ADC (12-bit, oversampling ×8).
- Monta um frame binário de 24 bytes com HMAC-SHA256 + CRC-16.
- Transmite via LoRa 915 MHz a cada 30 segundos.
- Entra em deep sleep entre leituras para durar meses por carga.

Sensores capacitivos foram escolhidos por não enferrujarem — condição crítica para uso permanente enterrado no solo.

### Camada 2 — Receptor (na casa do produtor)

O **receptor** é um par de Picos na casa do produtor, com energia AC:

- **Pico RX** — recebe o sinal LoRa, verifica CRC-16 (integridade) e HMAC-SHA256 (autenticidade), descarta duplicatas pelo número de sequência.
- **Pico W WiFi** — encaminha os dados para a API via HTTP POST com retry exponencial (3 tentativas).

Separar RX e WiFi em dois Picos permite que cada um faça bem uma coisa: o RX cuida do rádio com timing preciso; o WiFi cuida da rede.

### Camada 3 — Servidor

- **API REST** (NestJS/TypeScript) — valida o payload, persiste em SQLite, retorna 201.
- **Dashboard** (React 19 + Vite) — exibe leituras em tempo real via polling a cada 30 s.
- **Bot WhatsApp** (planejado) — envia alertas prescritivos ("irrigue X mm hoje às 6h").

---

## Protocolo de comunicação

| Trecho | Protocolo | Formato |
|---|---|---|
| Sensor → Pico TX | ADC analógico | int 0–4095 |
| Pico TX → Pico RX | LoRa 915 MHz | Frame binário 24 B |
| Pico RX → API | HTTP (MVP) / HTTPS (prod) | JSON |
| API → SQLite | in-process | SQL |

### Frame binário (24 bytes, little-endian)

```
[device_id: 8B] [seq: 2B] [s1: 2B] [s2: 2B] [s3: 2B] [bat_mv: 2B] [hmac4: 4B] [crc16: 2B]
```

- `device_id` — serial único gravado em hardware no RP2040/RP2350.
- `seq` — contador persistido em flash; receptor usa para descartar duplicatas.
- `s1/s2/s3` — ADC dos sensores de solo.
- `bat_mv` — tensão da bateria (alerta de carga baixa).
- `hmac4` — 4 bytes do HMAC-SHA256 com PSK por dispositivo (autenticação).
- `crc16` — CRC-16/CCITT-FALSE (integridade em trânsito).

O frame de 24 B cabe confortavelmente no payload LoRa mesmo em SF10/BW125 (limite ~51 B).

---

## Stack de software

| Camada | Tecnologia | Motivação |
|---|---|---|
| Firmware | C++17, PlatformIO, Pico SDK | Controle de memória, timing ADC, deep sleep, SHA-256 puro sem deps externas |
| Backend | NestJS 11, TypeScript strict | Tipagem forte, class-validator, estrutura modular |
| Frontend | React 19, Vite 8 | Iteração rápida, HMR, componentes reativos |
| Banco MVP | SQLite + better-sqlite3 | Zero infra, deploy simples, migração para PostgreSQL planejada |

---

## Contexto e restrições

- **Frequência LoRa:** 915 MHz, faixa ISM livre no Brasil (Anatel Resolução 680). Duty cycle deve ser respeitado.
- **Alcance:** 300 m–2 km dependendo de SF e linha de visão. SF7 para curto alcance / maior throughput; SF10 para longa distância.
- **Público-alvo:** produtor do Perímetro Irrigado Nilo Coelho (CODEVASF) — sem conhecimento técnico; o sistema deve ser autoexplicativo.
- **Custo:** cada nó de campo deve custar menos de R$ 200 em componentes.

---

## O que está fora do escopo do MVP

- Múltiplos receptores / mesh LoRa.
- Atuação automática (abertura/fechamento de válvula).
- Banco PostgreSQL (planejado para produção).
- TLS verificado (planejado para produção; MVP usa HTTP local).
- Bot WhatsApp (planejado para S3+).
- Sincronização offline-first no dashboard.

---

## Referências internas

- [`docs/architecture.md`](./architecture.md) — diagrama detalhado e tabela de protocolos.
- [`docs/decisions/`](./decisions/) — registro de todas as decisões de arquitetura (ADRs).
- [`docs/glossary.md`](./glossary.md) — termos técnicos e agrícolas.
