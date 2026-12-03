# Smart Campus: monitoreo ambiental y de afluencia multipunto

Proyecto final de **Implementación de internet de las cosas** (Grupo 502), Tecnológico de Monterrey, Campus Estado de México.

**Equipo:** Alexa Villavicencio Vargas (A01662952) · Farid Enif Presbítero Medina (A01754255)

## Descripción

Sistema IoT que mide temperatura, humedad, ruido, movimiento, obstáculos y distancia en el acceso de un aula. Los nodos publican por MQTT, Node-RED valida y guarda en SQL Server, y un dashboard web muestra los datos y evalúa las condiciones del espacio.

![Diagrama](docs/diagrama.png)

## Hardware y pines

| Nodo | Sensor | Pin |
|---|---|---|
| ESP32 | DHT11 | GPIO27 |
| ESP32 | Sonido KY-037 (AO / DO) | GPIO35 / GPIO33 |
| Arduino UNO Q | PIR HC-SR501 | D2 |
| Arduino UNO Q | IR FC-51 | D3 |
| Arduino UNO Q | HC-SR04 (TRIG / ECHO) | D4 / D5 |

El ECHO del HC-SR04 pasa por un divisor de voltaje (UNO Q a 3.3 V). ESP32 y UNO Q comparten GND.

## Comunicación

- Red: hotspot de Windows de la laptop (2.4 GHz)
- Broker: Mosquitto en `192.168.137.1:1883`
- Tópicos: `smartcampus/{ubicacion}/{dispositivo}/{variable}`, un valor por tópico

| Tópico | Valor |
|---|---|
| `smartcampus/ubicacion1/unoq/pir` | 0 / 1 |
| `smartcampus/ubicacion1/unoq/ir` | 0 / 1 |
| `smartcampus/ubicacion1/unoq/dist` | cm (2–400) |
| `smartcampus/ubicacion1/esp32/temp` | °C (0–50) |
| `smartcampus/ubicacion1/esp32/hum` | % (20–90) |
| `smartcampus/ubicacion1/esp32/sonido` | 0–4095 |
| `smartcampus/ubicacion1/esp32/sonido_det` | 0 / 1 |
| `smartcampus/ubicacion1/{unoq,esp32}/estado` | online / offline (retenido, LWT) |

Las lecturas fuera de rango no se publican.

## Estructura

```
firmware/smartcampus/   smartcampus.ino (un sketch para UNO Q y ESP32) + smartcampus.py (Linux del UNO Q)
firmware/esp32_prueba/  prueba de DHT11 y micrófono sin Wi-Fi
node-red/               nodered_flow.json
dashboard/              dashboard.py (Flask) + dashboard.html
sql/                    crear_tabla.sql
pruebas/                pruebas iniciales del UNO Q (led, bridge, mqtt)
docs/                   diagrama, fotos y evidencias
```

## Cómo correrlo

1. Activar el hotspot de la laptop y arrancar Mosquitto en el puerto 1883.
2. Levantar SQL Server 2022 y correr `sql/crear_tabla.sql` (base `tc1004b`, tabla `prj`).
3. Node-RED: ☰ → Import → `node-red/nodered_flow.json`, configurar la conexión a SQL Server y Deploy.
4. ESP32: en `smartcampus.ino` poner SSID y contraseña del hotspot y compilar con `esp32:esp32:esp32`.
5. UNO Q: compilar `smartcampus.ino` con `arduino:zephyr:unoq` y correr `smartcampus.py` en el lado Linux.
6. Dashboard:
   ```powershell
   pip install flask pymssql
   $env:SQL_PASSWORD="..."; python dashboard/dashboard.py
   ```
   Abrir `http://localhost:8000` o, desde el celular en el hotspot, `http://192.168.137.1:8000`.

## Lógica de alertas (Node-RED y dashboard)

| Variable | Alerta |
|---|---|
| Temperatura | > 30 °C alta, < 15 °C baja |
| Humedad | > 70 % alta, < 30 % baja |
| Sonido | > 1500 ruido alto |
| Distancia | < 20 cm objeto cercano |
| PIR / IR / sonido_det | 1 = evento detectado |

## Evidencias

| Prototipo | Lecturas en MQTT y SQL Server |
|---|---|
| ![](docs/prototipo_frente.jpg) | ![](docs/evidencia_mqtt_sql.png) |
