from arduino.app_utils import App, Bridge


def on_message(msg: str):
    print(f"[MCU] {msg}", flush=True)


def main():
    Bridge.provide("on_message", on_message)
    print("Waiting for messages from STM32U585 (Ctrl+C to stop)...", flush=True)
    App.run()


if __name__ == "__main__":
    main()
    