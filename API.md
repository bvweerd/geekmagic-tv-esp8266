# HTTP API

Base address: `http://smartclock.local` or the address on the display. There is no login and no HTTPS.

| Request | Function |
|---|---|
| `GET /app.json` | `{"theme":0,"brt":70,"img":"","gmtOffset":3600}` |
| `GET /space.json` | Storage in bytes: `{"total":1024000,"free":1007616}` |
| `GET /brt.json` | Brightness as text: `{"brt":"70"}` |
| `GET /version.json` | `{"version":"2.2.4"}` |
| `GET /log` | The latest log lines, as text |
| `GET /scan` | WiFi networks: `[{"ssid":"Home","rssi":-60,"encryption":4}]` (7 = open). Takes a few seconds. |
| `GET /set?...` | Changes settings, see below |
| `POST /doUpload?dir=/image/` | Uploads a JPEG file (multipart field `file`) |
| `GET /delete?file=/image/a.jpg` | Deletes a file |
| `POST /api/update` | Shows a message below the date, see below |
| `POST /connect` | Connects to a network (form fields `ssid` and `password`). On failure the clock returns to the previous network. |
| `POST /reconfigurewifi` | Opens the setup portal for three minutes |
| `POST /factoryreset` | Erases settings, files and the WiFi network, then restarts |
| `GET /update`, `POST /update` | Page for, and upload of, new firmware (multipart field `update`). Restarts after success. |

Answers: 200 done, 400 wrong value or failed upload (the text says why), 403 request from another website, 404 not found, 405 use POST.

## `/set`

| Parameter | Value |
|---|---|
| `brt` | Brightness, 0-100 |
| `gmt` | Offset from UTC in seconds, -43200 to 50400 |
| `img` | Path of an uploaded image, for example `/image/a.jpg`; empty shows the clock |
| `theme` | 0-10. Stored for the GeekMagic API, but has no effect. |
| `clear=image` | Erases all uploaded images |

Combine parameters with `&`. If one value is wrong, nothing changes. Without a known parameter the answer is `No action`.

## `/doUpload`

Only `dir=/image/` is accepted, and the path may have 63 characters in total; the file system limits the name itself to 31. All images are erased at every start.

```bash
curl -F "file=@photo.jpg" "http://smartclock.local/doUpload?dir=/image/"
curl "http://smartclock.local/set?img=/image/photo.jpg"
```

## `/api/update`

JSON object. `line1` is the message (at most 63 characters); it stays until the next update. Without `line1` the message disappears. The clock is shown instead of an image. Other fields are ignored.

```yaml
# Home Assistant
rest_command:
  smartclock_message:
    url: http://smartclock.local/api/update
    method: POST
    content_type: application/json
    payload: '{{ {"line1": message} | to_json }}'
```

## Changed since 2.2.4

- `/factoryreset`, `/reconfigurewifi` and `/connect` accept `POST` only: use `curl -X POST ...`. With `GET`, any web page could reset the clock with a link or an image.
- Requests that a browser sends from another website are refused (403). Scripts and Home Assistant do not send an `Origin` or `Referer` header and are not affected.
- Wrong values give 400 instead of being stored as 0. A missing image gives 404.
- Uploads outside `/image/` are refused.
- A message stays on the screen; it used to disappear within a second.
