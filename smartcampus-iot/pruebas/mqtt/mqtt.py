import paho.mqtt.client as mqtt
from arduino.app_utils import App, Bridge

BROKER_IP = "192.168.137.1"  # Remote Server or PC IP
BROKER_PORT = 1883
TOPIC_SWITCH_0 = "switch0"
TOPIC_SWITCH_1 = "switch1"

mqtt_client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)


def on_connect(client, userdata, flags, reason_code, properties):
    print(f"[MQTT] Connected to {BROKER_IP}:{BROKER_PORT} (rc={reason_code})", flush=True)


def on_switches(sw0: bool, sw1: bool):
    """Triggered by the STM32 MCU via Bridge.notify('on_switches', sw0, sw1)"""
    val0 = 1.0 if sw0 else 0.0
    val1 = 1.0 if sw1 else 0.0
    state0 = "ON " if sw0 else "OFF"
    state1 = "ON " if sw1 else "OFF"

    print(f"[MCU] switch0 (D2): {state0} ({val0}) | switch1 (D3): {state1} ({val1})", flush=True)
    mqtt_client.publish(TOPIC_SWITCH_0, val0)
    mqtt_client.publish(TOPIC_SWITCH_1, val1)
    print(f"[MCU -> MQTT] {TOPIC_SWITCH_0}={val0} | {TOPIC_SWITCH_1}={val1}", flush=True)


def main():
    mqtt_client.on_connect = on_connect
    mqtt_client.connect(BROKER_IP, BROKER_PORT, 60)
    mqtt_client.loop_start()

    Bridge.provide("on_switches", on_switches)
    print("Forwarding STM32U585 switch0/switch1 states to MQTT (Ctrl+C to stop)...", flush=True)

    try:
        App.run()
    finally:
        mqtt_client.loop_stop()
        mqtt_client.disconnect()


if __name__ == "__main__":
    main()
