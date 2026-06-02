# HydraSync — Prompts de Geração de Imagem

Prompts otimizados para **Midjourney** (recomendado) ou DALL-E 3.
Para Midjourney, adicione `--ar 16:9 --v 6.1` ao final de cada prompt.

---

## 1. Protótipo pico-dht (Etapa 0)

> Montagem em protoboard do protótipo de bancada com DHT11, sensor de solo e LCD.

```
Close-up photo of a Raspberry Pi Pico W microcontroller on a white breadboard,
connected to a DHT11 temperature-humidity sensor (blue module) on GPIO15,
a capacitive soil moisture sensor (HW-080, green PCB) with analog and digital
output wires, and a 16x2 I2C LCD display showing "H:65.4% T:27.2C" on the
first line and "dry  28% HTTP:201" on the second. Neat jumper wire routing,
bright lab lighting, shallow depth of field, photorealistic, DSLR product shot.
```

---

## 2. Nó de campo — interior da caixinha (Pico TX)

> Vista interna do nó de campo: Pico 2, módulo LoRa e gestão de bateria.

```
Macro photo of the inside of a weatherproof ABS enclosure (IP65) mounted on a
short wooden stake in a farm field. Inside: a Raspberry Pi Pico 2 (RP2350)
connected via SPI to a LoRa module (DX-LR22, black PCB, U.FL antenna connector),
a 18650 lithium battery in a holder, and a small solar charge controller board.
Wires exit through a grommet toward buried soil moisture sensors. Natural sunlight,
slightly dusty, rustic agricultural feel, photorealistic.
```

---

## 3. Nó de campo — instalado na lavoura

> Cena externa mostrando o nó completo instalado entre as plantações.

```
Outdoor photorealistic scene of a small white waterproof IoT enclosure (10x7 cm)
zip-tied to a metal irrigation stake in a Brazilian semi-arid drip-irrigation farm.
A 5W monocrystalline solar panel is mounted on top of the box facing the sun.
Two thin cables run into the red laterite soil toward buried capacitive soil
moisture sensors. Lush green grapevines in rows in the background under a clear
blue sky. Golden hour lighting, Vale do São Francisco, Pernambuco, Brazil.
Photorealistic, drone-eye low angle shot.
```

---

## 4. Link LoRa — campo e receptor

> Diagrama visual mostrando a comunicação LoRa entre o campo e a casa do produtor.

```
Wide photorealistic scene of a Brazilian drip-irrigation farm at sunset. In the
foreground, a small white IoT sensor box on a stake in the soil with a small solar
panel, LoRa antenna visible. In the middle ground, rows of grapevines. In the
background, 300 meters away, a simple rural house with a white receiver box
mounted on the exterior wall and a 915 MHz LoRa antenna. A translucent blue
wireless radio wave arc visually connects the two devices. Warm golden light,
dust in the air, photorealistic, cinematic wide angle.
```

---

## 5. Receptor (Pico RX) — instalado na parede da casa

> O receptor fixado na parede da casa do produtor, próximo ao roteador WiFi.

```
Photorealistic photo of a small white waterproof enclosure (IP54) screwed onto
the interior wall of a simple rural Brazilian house. The box has a LoRa antenna
stub protruding from the top. Next to it on the wall is a home WiFi router with
green blinking lights. A USB power cable runs to a phone charger in a wall socket
below. Simple painted concrete wall, natural indoor lighting, documentary style.
```

---

## 6. Dashboard no navegador

> O dashboard web do HydraSync aberto em um laptop.

```
Overhead photo of a laptop on a wooden farmhouse table displaying a dark-themed
web dashboard called "HydraSync". The dashboard shows three soil moisture gauge
charts (labeled Sensor 1, Sensor 2, Sensor 3) with percentages around 35-70%,
a line chart of humidity over the last 24 hours, a small battery status indicator
showing 87%, and a last-reading timestamp. A cup of coffee and a straw hat are
on the table beside the laptop. Warm natural light from a window. Photorealistic.
```

---

## 7. Alerta WhatsApp no celular do produtor

> O produtor no campo recebendo a recomendação de irrigação pelo WhatsApp.

```
Photorealistic photo of a weathered hand holding a smartphone outdoors in a
Brazilian farm. The phone screen shows a WhatsApp chat with a bot message in
Portuguese: "🌱 HydraSync: Sensor 2 com umidade 28%. Recomendamos irrigar 12mm
hoje às 06:00h." The background is blurred rows of grapevines in the Vale do
São Francisco, bright midday sun. Candid documentary style.
```

---

## 8. Conceito do sistema completo (hero image)

> Imagem conceitual mostrando todo o pipeline do HydraSync numa única cena.

```
Cinematic split-scene illustration, photorealistic render. Left third: underground
cross-section showing three capacitive soil sensors buried near plant roots in
red laterite soil, wires running up to a solar-powered IoT node on the surface.
Center: the LoRa 915 MHz radio wave arc crossing a semi-arid Brazilian farm
landscape under a dramatic sunset sky. Right third: inside a rural house, a Pico
W receiver relaying data via WiFi to a glowing laptop screen showing the HydraSync
dashboard with moisture charts. Cohesive warm-to-cool lighting transition,
cinematic composition, ultra detailed.
```

---

## Dicas de uso no Midjourney

- Adicione `--ar 16:9` para banners e apresentações.
- Adicione `--ar 4:3` para slides de documentação.
- Use `--style raw` para resultado mais fotográfico e menos "artístico".
- Para iterar em uma imagem: use o botão **Vary (Subtle)** para ajustes pequenos.
- Se o LCD ou texto aparecer errado (comum em IAs), use o Photoshop / Canva para corrigir o texto manualmente.
