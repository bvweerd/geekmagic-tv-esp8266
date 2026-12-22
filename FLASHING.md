# First install over UART

The first install needs a USB-to-TTL converter. Later updates go over WiFi.

> [!CAUTION]
> - Set the converter to **3.3 V**. 5 V destroys the ESP8266.
> - Power the clock with **its own USB cable**, never from the converter. Leave VCC of the converter unconnected.
> - Disconnect the power before you change any wire.
> - If the board gets hot, disconnect the power at once and check the voltage and the wires.

## You need

- A USB-to-TTL converter (CP2102, CH340, FT232RL or similar) and four jumper wires
- The clock with its USB cable
- `smartclock-vX.Y.Z.bin` from the [releases](https://github.com/bvweerd/geekmagic-tv-esp8266/releases), or `.pio/build/nodemcuv2/firmware.bin` that you [built yourself](CONTRIBUTING.md)
- Chrome or Edge

## Wires

![UART connector on the board](assets/UART-pinout.jpg)

| From | To |
|---|---|
| Converter TX | Board RX (crossed) |
| Converter RX | Board TX (crossed) |
| Converter GND | Board GND |
| Board GPIO0 | Board GND, for flash mode |

## Install

1. Connect all wires while the clock has no power.
2. Plug the converter into the computer.
3. Plug in the USB cable of the clock. Because GPIO0 is connected to GND, it starts in flash mode.
4. Open [web.esphome.io](https://web.esphome.io/), choose **Connect** and select the converter.
5. Choose **Install**, select the `.bin` file and wait until it is done.
6. Disconnect the power, remove the wire from GPIO0 to GND, and connect the power again.

The display now shows the name and password of the network `SmartClock-Setup`. Continue with [First start](README.md#first-start).

### From the command line

```bash
pip install esptool
esptool --port /dev/ttyUSB0 erase-flash
esptool --port /dev/ttyUSB0 write-flash 0x0 firmware.bin
```

On Windows the port is `COM3` or similar, on macOS `/dev/cu.usbserial-*`.

## Problems

| Problem | Solution |
|---|---|
| The browser shows no port | Use Chrome or Edge, close other programs that use the port, try another cable, install the driver of the converter (CH340 or CP210x). |
| Linux: no access to the port | `sudo setfacl -m u:$USER:rw /dev/ttyUSB0`, or permanently `sudo usermod -aG dialout $USER` and log in again. |
| "Failed to connect", "Timed out waiting for packet header" | Check that TX and RX are crossed and that GPIO0 is connected to GND **before** the power goes on. Disconnect the power and try again. |
| The clock does not start afterwards | Remove the wire from GPIO0. Erase the flash and install again. Read the serial log at 115200 baud. |
