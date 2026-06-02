# TODO — HydraSync

Tarefas pendentes organizadas por área. Sem ordem de prioridade dentro de cada seção — priorize conforme a etapa do roadmap que estiver em andamento.

---

## Hardware / Firmware

- [ ] **Etapa 2** — `pico-rx`: implementar leitura dos 3 ADCs com oversampling ×8 e `frame_pack()`
- [ ] **Etapa 3** — `pico-rx`: integrar WiFi (cyw43) + `POST /readings` com retry exponencial
- [ ] **Etapa 4** — `pico-rx`: persistir `seq` em flash para sobreviver a resets
- [ ] **Etapa 5** — `pico-rx`: deep sleep entre leituras para operação por bateria
- [ ] **Etapa 6** — `pico-tx`: link LoRa via SX1276/RFM95 + deduplicação por `seq` no receptor
- [ ] **Etapa 7** — TLS com verificação de certificado + CA embarcada no firmware
- [ ] Substituir DHT11 do `pico-dht` por sensor de temperatura mais preciso (ex: DS18B20 ou SHT31)
- [ ] Tornar `API_URL` configurável via captive portal (hoje hardcoded em `main.cpp`)
- [ ] Calibração do HW-080: expor `SOIL_DRY_RAW` / `SOIL_WET_RAW` via portal de configuração
- [ ] Testes de integração com Wokwi para `pico-rx` (ADC simulado + WiFi simulado)

---

## Backend

- [ ] Migrar de SQLite para PostgreSQL (ver [ADR 0002](./docs/decisions/0002-sqlite-para-mvp.md))
- [ ] Adicionar Prisma ORM + migration inicial do schema atual
- [ ] Implementar `GET /irrigate` com lógica real (hoje é mock) — consumir dados reais de leitura + regras de solo
- [ ] Integrar API de clima (ex: Open-Meteo) para alimentar a recomendação de irrigação
- [ ] Autenticação: API key por dispositivo no header `Authorization` do `POST /readings`
- [ ] Rate limiting no `POST /readings` para evitar flood de dados corrompidos
- [ ] Endpoint `GET /readings/:deviceId` para filtrar por dispositivo
- [ ] Paginação no `GET /readings` (hoje retorna sempre os últimos 20)
- [ ] Alertas: lógica de detecção (solo abaixo de X% por N leituras consecutivas)
- [ ] Integração WhatsApp Cloud API para envio de alertas prescritivos
- [ ] Suporte a múltiplos dispositivos: `device_id` como chave de partição nas queries
- [ ] Health check mais completo: incluir status do banco e última leitura recebida

---

## Frontend

- [ ] Adicionar biblioteca de gráficos (Recharts ou Chart.js) para série temporal de leituras
- [ ] Gráfico de umidade do solo ao longo do tempo por dispositivo
- [ ] Filtro por `device_id` no dashboard (quando houver múltiplos sensores)
- [ ] Trocar polling por SSE ou WebSocket para atualizações em tempo real
- [ ] Página de configurações: listar dispositivos cadastrados, renomear, etc.
- [ ] Exibir recomendação de irrigação real (quando `/irrigate` for implementado)
- [ ] Notificações no browser (Web Notifications API) para alertas críticos
- [ ] Responsividade mobile: dashboard usável no celular do produtor
- [ ] Internacionalização: garantir que datas/números usam formato `pt-BR` em todos os componentes

---

## Infraestrutura / DevOps

- [ ] Dockerfile para o servidor (Node + SQLite → depois Postgres)
- [ ] `docker-compose.yml` atualizado para subir servidor + postgres juntos
- [ ] CI: GitHub Actions para rodar `pnpm lint`, `pnpm test` e `pio test -e native` em cada PR
- [ ] Deploy: definir ambiente de produção (VPS, Railway, Fly.io, etc.)
- [ ] Variável `API_URL` no firmware configurável por ambiente (dev vs. prod)
- [ ] Backup automático do `hydrasync.db` (cron ou script) antes da migração para Postgres

---

## Documentação

- [ ] Contrato OpenAPI (Swagger) para os endpoints da API
- [ ] Diagrama de pinagem do `pico-dht` e do `pico-rx` (GPIO → sensor)
- [ ] Guia de calibração do sensor HW-080 (procedimento seco/molhado)
- [ ] Guia de provisionamento do `pico-dht` (captive portal passo a passo)
- [ ] Atualizar `docs/architecture.md` quando LoRa (Etapa 6) for implementado
