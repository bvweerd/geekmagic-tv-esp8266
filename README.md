# Custom firmware for the GeekMagic SmallTV clock (ESP8266)

Shows the time, the date, your own messages and JPEG images on the clock's 240 x 240 display. It speaks the GeekMagic HTTP API, so the Home Assistant integration [geekmagic-hacs](https://github.com/adrienbrault/geekmagic-hacs) can use it.

Tested on the SmallTV Ultra (ESP8266) only. The SmallTV Pro has an ESP32 and needs different firmware.

> [!WARNING]
> - **First install over UART only.** Installing over WiFi from the original firmware or ESPHome does not work: erase the clock and follow [FLASHING.md](FLASHING.md).
> - **Flash memory wears out.** Every uploaded image is written to flash. Do not upload new images every few seconds, all day long.
> - **There is no login.** Everyone on your network can control the clock and replace its firmware. Use it on a network you trust. Requests from other websites are refused.

## First start

1. The clock opens its own network, `SmartClock-Setup`. Its name, password (new at every start) and address are on the display.
2. Connect to that network and open `http://192.168.4.1`.
3. Under **WiFi**, choose **Scan networks**, pick yours and connect. The clock restarts, then shows its new address at the top of the screen.

## Use

Open `http://smartclock.local` or the address on the display. The page sets brightness and timezone, uploads and shows images, changes the WiFi network, updates the firmware and resets the clock. [API.md](API.md) describes the same functions for scripts and Home Assistant.

- **Timezone** is a fixed offset in seconds (3600 = one hour). Change it yourself for daylight saving time.
- **Images** must be baseline JPEG, 240 x 240. They are erased at every start.
- **Button** (GPIO4, if you added one): press briefly to switch between the clock and the image, hold for two seconds to switch the backlight off or on.

### Update

Download the `.bin` file of a [release](https://github.com/bvweerd/geekmagic-tv-esp8266/releases), open **Firmware update** on the page of the clock and upload it. Settings are kept.

Scripts written for version 2.2.4 or older: see [Changed since 2.2.4](API.md#changed-since-224).

## When something goes wrong

| Problem | What happens, or what to do |
|---|---|
| WiFi is unavailable | After five attempts the clock opens `SmartClock-Setup`. It keeps the saved network and tries it again every five minutes, unless someone is connected to `SmartClock-Setup`. |
| Wrong WiFi network or password | Connect to `SmartClock-Setup` and choose the network again. |
| The page cannot be reached | Switch the power on and off five times, each time within ten seconds of switching it on. This erases all settings and the WiFi network. |
| The clock keeps restarting | After five failed starts it resets brightness, timezone and image by itself. If that does not help, flash it over UART. |
| `smartclock.local` is not found | Use the address at the top of the display. |
| The time shows `--:--:--` | The clock has not reached `pool.ntp.org` yet. |
| An image does not show | Save it again as baseline (not progressive) JPEG, 240 x 240. |

## Development

See [CONTRIBUTING.md](CONTRIBUTING.md). License: [MIT](LICENSE).
