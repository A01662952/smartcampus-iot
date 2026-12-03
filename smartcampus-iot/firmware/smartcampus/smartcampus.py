"""
smartcampus.py — Arduino UNO Q (Linux / MPU)

Mismo patrón que mqtt.py: el MCU manda las lecturas con
Bridge.notify("on_sensores", pir, ir, dist) y aquí un for recorre el
diccionario SENSORES y publica un valor simple por tópico:

  smartcampus/ubicacion1/unoq/pir   -> 1.0
  smartcampus/ubicacion1/unoq/ir    -> 0.0
  smartcampus/ubicacion1/unoq/dist  -> 23.4

Node-RED guarda cada mensaje en dbo.prj (timestamp, sensor=tópico, value).
Lecturas fuera de rango no se publican. Estado en .../estado (online/offline).
Ejecutar con la tarea "Arduino UNO Q: Run Current Python Script via SSH".
"""

from datetime import datetime

import paho.mqtt.client as mqtt
from arduino.app_utils import App, Bridge

BROKER_IP = "192.168.137.1"
BROKER_PORT = 1883
UBICACION = "ubicacion1"
DISPOSITIVO = "unoq"
BASE = f"smartcampus/{UBICACION}/{DISPOSITIVO}"

# Diccionario de sensores: mismo orden que Bridge.notify en el .ino
SENSORES = {
    "pir":  {"nombre": "Movimiento (PIR)", "unidad": "bool", "min": 0, "max": 1,   "dec": 0},
    "ir":   {"nombre": "Obstaculo (IR)",   "unidad": "bool", "min": 0, "max": 1,   "dec": 0},
    "dist": {"nombre": "Distancia",        "unidad": "cm",   "min": 2, "max": 400, "dec": 1},
}

mqtt_client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=f"{UBICACION}-{DISPOSITIVO}")


def on_connect(client, userdata, flags, reason_code, properties):
    print(f"[MQTT] Conectado a {BROKER_IP}:{BROKER_PORT} (rc={reason_code})", flush=True)
    client.publish(f"{BASE}/estado", "online", qos=1, retain=True)


def on_disconnect(client, userdata, flags, reason_code, properties):
    print(f"[MQTT] Desconectado (rc={reason_code}), reintentando...", flush=True)


def texto(valor: float, s: dict) -> str:
    if s["unidad"] == "bool":
        return "SI" if valor else "NO"
    return f"{valor} {s['unidad']}"


def on_sensores(*valores):
    """Llamada por el MCU cada 2 s: publica cada sensor en su tópico."""
    if len(valores) != len(SENSORES):
        print(f"[ERROR] Se esperaban {len(SENSORES)} valores y llegaron {valores}", flush=True)
        return

    conectado = mqtt_client.is_connected()
    lineas = ["", f"=========== UNO Q | {UBICACION} | {datetime.now():%H:%M:%S} ==========="]

    for (clave, s), v in zip(SENSORES.items(), valores):
        try:
            v = round(float(v), s["dec"])
        except (ValueError, TypeError):
            v = None
        if v is None or not s["min"] <= v <= s["max"]:
            lineas.append(f"  {s['nombre']:<18} --  (invalido, no se envia)")
            continue
        mqtt_client.publish(f"{BASE}/{clave}", v, qos=1)
        lineas.append(f"  {s['nombre']:<18} {texto(v, s):<10} -> {BASE}/{clave}")

    lineas.append(f"  {'MQTT':<18} {'enviado' if conectado else 'en cola (sin conexion)'}")
    print("\n".join(lineas), flush=True)


def main():
    mqtt_client.on_connect = on_connect
    mqtt_client.on_disconnect = on_disconnect
    mqtt_client.will_set(f"{BASE}/estado", "offline", qos=1, retain=True)
    mqtt_client.reconnect_delay_set(min_delay=1, max_delay=30)
    mqtt_client.connect_async(BROKER_IP, BROKER_PORT, 60)   # no se cae si el broker aún no responde
    mqtt_client.loop_start()

    Bridge.provide("on_sensores", on_sensores)
    print("Enviando sensores del STM32U585 a MQTT (Ctrl+C para detener)...", flush=True)

    try:
        App.run()
    finally:
        mqtt_client.publish(f"{BASE}/estado", "offline", qos=1, retain=True)
        mqtt_client.loop_stop()
        mqtt_client.disconnect()


if __name__ == "__main__":
    main()
