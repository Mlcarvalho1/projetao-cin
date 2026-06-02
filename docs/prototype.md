# HydraSync — Protótipo com LoRa

Este documento descreve o primeiro protótipo completo do HydraSync: o sistema de ponta a ponta com link LoRa entre o nó de campo e o receptor WiFi.

---

## Contexto: o que veio antes

Antes deste protótipo foi construído o **pico-dht** (Etapa 0): um único Raspberry Pi Pico W com sensor DHT11 (temperatura do ar) e HW-080 (umidade do solo) que se conecta direto ao WiFi e envia dados para a API. Ele **não usa LoRa** e não representa a arquitetura final.

O pico-dht serviu para validar:
- O contrato do endpoint `POST /readings` com hardware real.
- A calibração do sensor HW-080 (`SOIL_DRY_RAW = 1023`, `SOIL_WET_RAW = 35`).
- O captive portal de provisionamento WiFi via LittleFS.

Tudo isso foi confirmado antes de investir no link de rádio. A partir daqui, o LoRa entra.

---

## O que este protótipo implementa

```
[Solo] ──── ADC ──── [Pico TX]
                         │
                      LoRa 915 MHz
                         │
                     [Módulo LoRa RX]
                         │
                     [Pico RX + WiFi]
                         │
                      HTTP POST
                         │
                       [API]
                         │
                    [Dashboard]
```

### Dois dispositivos, uma missão cada

| Dispositivo | Localização | Alimentação | Função |
|---|---|---|---|
| **Pico TX** (Pico 2) | Campo / lavoura | Bateria 18650 + solar | Ler sensores, montar frame, transmitir via LoRa |
| **Pico RX** (Pico 2 W) | Casa do produtor | Tomada AC | Receber LoRa, validar frame, enviar para API via WiFi |

---

## Hardware necessário

### Nó de campo (Pico TX)

| Componente | Quantidade | Observação |
|---|---|---|
| Raspberry Pi Pico 2 (RP2350, sem W) | 1 | Sem WiFi — não é necessário no campo |
| Módulo LoRa DX-LR22-900T22D | 1 | 915 MHz, SPI, antena U.FL. Ver `docs/LoRa/` |
| Sensor capacitivo de umidade do solo | 1–3 | Conectar em ADC0 (GP26), ADC1 (GP27), ADC2 (GP28) |
| Bateria 18650 | 1 | ~3,7 V, capacidade mínima 2000 mAh |
| Placa de carga solar + boost 3,3 V | 1 | Entrada do painel → saída 3,3 V para o Pico |
| Painel solar 5 W | 1 | Para recarga da bateria |
| Antena 915 MHz (conector U.FL ou SMA) | 1 | Comprimento ideal ~82 mm (λ/4) |

### Receptor (Pico RX)

| Componente | Quantidade | Observação |
|---|---|---|
| Raspberry Pi Pico 2 W (RP2350 + WiFi) | 1 | WiFi nativo CYW43439 |
| Módulo LoRa DX-LR22-900T22D | 1 | Mesmo modelo do TX |
| Fonte 5 V / USB | 1 | Energia da tomada AC |
| Antena 915 MHz | 1 | Mesma especificação do TX |

---

## Módulo LoRa: DX-LR22-900T22D

O módulo escolhido é o **DX-LR22-900T22D** (banda 900 MHz, potência +22 dBm, interface SPI). Documentação técnica em [`docs/LoRa/`](./LoRa/).

### Pinagem SPI (Pico → módulo)

| Pico GP | Função LoRa | Descrição |
|---|---|---|
| GP10 | SCK | Clock SPI |
| GP11 | MOSI | Dados Pico → LoRa |
| GP12 | MISO | Dados LoRa → Pico |
| GP13 | NSS / CS | Chip select (ativo em LOW) |
| GP14 | RESET | Reset do módulo (ativo em LOW) |
| GP15 | DIO0 / IRQ | Interrupção: TX done / RX done |
| 3V3 | VCC | Alimentação 3,3 V |
| GND | GND | Terra comum |

### Parâmetros de RF

| Parâmetro | Valor MVP | Observação |
|---|---|---|
| Frequência | 915 MHz | ISM livre no Brasil (Anatel Res. 680) |
| Spreading Factor | SF7 (perto) / SF10 (distante) | SF7 ≈ 300 m, SF10 ≈ 2 km |
| Bandwidth | 125 kHz | Padrão para longa distância |
| Coding Rate | 4/5 | Compromisso throughput × correção |
| Potência TX | +14 dBm | Limite regulatório conservador |
| Duty cycle | < 1% | Exigência Anatel; 1 msg/30 s está dentro do limite |

---

## Protocolo: frame binário de 24 bytes

O frame foi projetado para caber no payload LoRa mesmo em SF10/BW125 (limite ~51 bytes).

```
Offset  Tamanho  Campo       Descrição
──────  ───────  ─────────   ─────────────────────────────────────────
  0       8 B   device_id   Serial único do chip RP2350 (hardware ID)
  8       2 B   seq         Contador uint16 LE, persistido em flash
 10       2 B   s1          ADC sensor 1 (0–4095, uint16)
 12       2 B   s2          ADC sensor 2
 14       2 B   s3          ADC sensor 3
 16       2 B   bat_mv      Tensão da bateria em mV
 18       4 B   hmac4       HMAC-SHA256(payload[0..17], PSK) — 4 bytes
 22       2 B   crc16       CRC-16/CCITT-FALSE sobre bytes 0..21
```

**Total: 24 bytes.** Dois níveis de proteção:
- **CRC-16** detecta corrupção em trânsito (ruído de rádio).
- **HMAC-SHA256** autentica a origem (impede injeção de frames falsos).

### API da biblioteca compartilhada (`hydrasync_proto`)

Localizada em `hardware/firmware/shared/`, compilada tanto pelo TX quanto pelo RX:

```cpp
// Montar frame para transmissão (TX)
void frame_pack(const Frame& f, const uint8_t psk[32], uint8_t out[24]);

// Desempacotar e validar frame recebido (RX)
FrameError frame_unpack(const uint8_t* buf, size_t len,
                        const uint8_t psk[32], Frame& out);

// Retornos possíveis de frame_unpack:
// OK         → frame válido
// BAD_LENGTH → tamanho errado
// BAD_CRC    → corrompido em trânsito
// BAD_HMAC   → origem não autenticada (frame rejeitado)
```

---

## Fluxo de operação

### Pico TX (a cada 30 segundos)

1. Acorda do deep sleep.
2. Lê ADC dos 3 sensores com oversampling ×8 (média de 8 amostras por canal).
3. Lê tensão da bateria via divisor resistivo no ADC3.
4. Monta `Frame` com `device_id`, `seq`, `s1`/`s2`/`s3`, `bat_mv`.
5. Chama `frame_pack()` com a PSK do dispositivo → 24 bytes.
6. Transmite via LoRa (SPI para o DX-LR22).
7. Incrementa `seq`, persiste em flash.
8. Volta para deep sleep (< 10 µA).

### Pico RX (escuta contínua)

1. Configura módulo LoRa em modo RX contínuo.
2. Aguarda interrupção DIO0 (frame recebido).
3. Lê os 24 bytes do buffer SPI.
4. Chama `frame_unpack()`:
   - `BAD_CRC` → descarta silenciosamente.
   - `BAD_HMAC` → descarta, loga suspeita.
   - `OK` → verifica `seq` contra janela de deduplicação.
5. Serializa para JSON, envia `POST /readings` via WiFi.
6. Retry exponencial em caso de falha HTTP (3 tentativas, backoff 1 s / 2 s / 4 s).

---

## Segurança

### PSK por dispositivo

Cada par TX/RX compartilha uma chave pré-compartilhada de 32 bytes, gerada com:

```bash
openssl rand -hex 32
```

A PSK fica em `hardware/firmware/shared/secrets.h` (não versionado — adicionar ao `.gitignore`):

```cpp
// secrets.h — NÃO COMMITAR
namespace aquasense {
    constexpr uint8_t PSK[32] = { 0xde, 0xad, /* ... */ };
}
```

### O que o HMAC protege e o que não protege

| Ameaça | Coberto? |
|---|---|
| Injeção de leituras falsas por terceiro | Sim — sem a PSK não é possível gerar um HMAC válido |
| Replay attack (retransmissão de frame antigo) | Parcialmente — `seq` com janela deslizante descarta duplicatas recentes |
| Confidencialidade (observar os valores) | Não — o frame não é cifrado; qualquer rádio ouve os bytes |
| TLS no link WiFi → API | MVP: HTTP sem TLS. Produção: HTTPS verificado |

---

## Energia do nó de campo

O objetivo é que o nó de campo funcione **meses sem intervenção**.

| Estado | Consumo típico |
|---|---|
| Deep sleep (RP2350) | ~180 µA |
| ADC + frame + TX LoRa (< 1 s ativo) | ~80 mA pico |
| Ciclo médio (99,9% dormindo) | < 0,5 mA equivalente |

Com bateria 18650 de 2500 mAh e painel solar de 5 W (recarga diária), a autonomia estimada é de vários meses mesmo sem sol por 3–4 dias consecutivos.

---

## Etapas de implementação

O firmware dos Picos TX e RX está estruturado em etapas sequenciais. Cada etapa valida um subsistema antes de avançar:

| Etapa | Descrição | Artefato |
|---|---|---|
| 0 | Protótipo WiFi direto (pico-dht) | `hardware/firmware/pico-dht` ✅ |
| 1 | Build do pico-rx linka com `hydrasync_proto`, imprime FRAME_SIZE | `hardware/firmware/pico-rx` (placeholder) |
| 2 | Pico RX lê ADC dos 3 sensores + bateria, monta Frame | `pico-rx/src/main.cpp` |
| 3 | Pico RX conecta ao WiFi, faz POST via `Uploader` com retry | `pico-rx/src/uploader.*` |
| 4 | Build do pico-tx linka com `hydrasync_proto`, imprime device_id | `hardware/firmware/pico-tx` (placeholder) |
| 5 | Pico TX lê ADC, monta Frame, chama `frame_pack()` | `pico-tx/src/main.cpp` |
| 6 | Pico TX transmite via LoRa; Pico RX recebe, valida, faz POST | Integração TX ↔ RX |
| 7 | Deep sleep no TX entre transmissões | `pico-tx` — `pico_sleep_ms()` |
| 8 | Dashboard exibe dados reais do campo | `client/src/pages/Dashboard.tsx` |
| 9 | Alertas WhatsApp (planejado) | `server/src/whatsapp/` |

---

## Como compilar e gravar

**Pré-requisito:** PlatformIO Core (`pip install platformio`).

```bash
# Pico TX
cd hardware/firmware/pico-tx
pio run              # compilar
pio run -t upload    # compilar + gravar (Pico em modo BOOTSEL)

# Pico RX
cd hardware/firmware/pico-rx
pio run
pio run -t upload

# Monitor serial (qualquer um dos dois)
pio device monitor -b 115200
```

### Antes de gravar: configurar a PSK

Copie o template e edite com a chave do par:

```bash
cp hardware/firmware/shared/include/hydrasync/secrets.h.example \
   hardware/firmware/shared/include/hydrasync/secrets.h
# edite secrets.h com a PSK gerada pelo openssl
```

TX e RX **precisam ter a mesma PSK**. Frames com PSK errada serão descartados com `BAD_HMAC`.

---

## Referências internas

- [`docs/architecture.md`](./architecture.md) — diagrama de camadas e tabela de protocolos.
- [`docs/decisions/0001-lora-em-vez-de-uart.md`](./decisions/0001-lora-em-vez-de-uart.md) — por que LoRa no lugar de UART.
- [`docs/decisions/0006-frame-binario-hmac-crc.md`](./decisions/0006-frame-binario-hmac-crc.md) — justificativa do frame de 24 bytes.
- [`docs/decisions/0007-prototipo-pico-dht.md`](./decisions/0007-prototipo-pico-dht.md) — Etapa 0 (pico-dht sem LoRa).
- [`docs/LoRa/`](./LoRa/) — datasheet e application guide do DX-LR22-900T22D.
