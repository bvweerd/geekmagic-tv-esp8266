import re
import socket
from datetime import UTC, datetime, timedelta

import pytest
from conftest import wait_until

JPEG = b"\xff\xd8\xff\xe0 not a real picture"
FIRMWARE = b"\xe9\x01\x02\x40" + b"\x00" * 5000
OTHER_SITE = {"Origin": "http://evil.example", "Referer": "http://evil.example/page"}


def shown_time(clock):
    return next((x for x in reversed(clock.screen()) if re.fullmatch(r"\d\d:\d\d:\d\d", x)), None)


def assert_time(clock, offset):
    expected = datetime.now(UTC) + timedelta(seconds=offset)
    shown = wait_until(lambda: shown_time(clock))
    hours, minutes, seconds = map(int, shown.split(":"))
    difference = (hours * 3600 + minutes * 60 + seconds) - (expected.hour * 3600 + expected.minute * 60 + expected.second)
    assert abs((difference + 43200) % 86400 - 43200) <= 4, f"{shown} instead of {expected:%H:%M:%S}"


def upload(clock, name="photo.jpg", content=JPEG, directory="/image/", **kwargs):
    return clock.post("/doUpload", params={"dir": directory}, files={"file": (name, content)}, **kwargs)


# ---------- settings and time ----------


def test_settings_and_time_survive_a_restart(clock):
    assert clock.get("/app.json").json() == {"theme": 0, "brt": 70, "img": "", "gmtOffset": 3600}
    assert_time(clock, 3600)

    # -9:30 also changes the date for part of the day
    assert clock.get("/set?gmt=-34200&brt=35").text == "OK"
    wait_until(lambda: (datetime.now(UTC) - timedelta(seconds=34200)).strftime("%d-%m-%Y") in clock.screen())
    clock.restart()

    settings = clock.get("/app.json").json()
    assert (settings["brt"], settings["gmtOffset"]) == (35, -34200)
    assert_time(clock, -34200)


@pytest.mark.parametrize("query", ["theme=99", "theme=-1", "gmt=999999", "gmt=1h", "brt=abc", "brt=", "img=/image/" + "x" * 80])
def test_invalid_setting_is_refused_and_changes_nothing(shared_clock, query):
    before = shared_clock.get("/app.json").json()
    assert shared_clock.get(f"/set?{query}").status_code == 400
    assert shared_clock.get("/app.json").json() == before


def test_brightness_is_limited(shared_clock):
    shared_clock.get("/set?brt=250")
    assert shared_clock.get("/brt.json").json() == {"brt": "100"}


def test_set_without_known_parameter(shared_clock):
    assert shared_clock.get("/set?page=1").text == "No action"


# ---------- display ----------


def test_message_stays_until_the_next_update(shared_clock):
    assert shared_clock.post("/api/update", json={"line1": "Hello there"}).text == "OK"
    before = shown_time(shared_clock)
    wait_until(lambda: shown_time(shared_clock) != before)
    assert "Hello there" in shared_clock.screen()
    # The clock draws a changed line only. An image and back draws everything that is still there.
    upload(shared_clock)
    shared_clock.get("/set?img=/image/photo.jpg")
    shared_clock.get("/set?img=")
    wait_until(lambda: "Hello there" in shared_clock.screen())


@pytest.mark.parametrize("value, shown", [(21.5, "21.5"), (True, "true"), ('Quote " and \\', 'Quote " and \\')])
def test_message_that_is_not_plain_text(shared_clock, value, shown):
    assert shared_clock.post("/api/update", json={"line1": value}).status_code == 200
    assert shown in shared_clock.screen()


@pytest.mark.parametrize("body", ["", "no json", "[1]", '"text"', '{"line1":'])
def test_update_with_invalid_json(shared_clock, body):
    assert shared_clock.post("/api/update", data=body).status_code == 400
    assert shared_clock.running()


def test_clock_is_complete_again_after_an_image(shared_clock):
    upload(shared_clock)
    assert shared_clock.get("/set?img=/image/photo.jpg").text == "OK"
    shared_clock.post("/api/update", json={})
    today = (datetime.now(UTC) + timedelta(hours=1)).strftime("%d-%m-%Y")
    wait_until(lambda: today in shared_clock.screen() and shown_time(shared_clock))


# ---------- images ----------


def test_image_that_does_not_exist(shared_clock):
    assert shared_clock.get("/set?img=/image/none.jpg").status_code == 404


def test_clear_images(shared_clock):
    assert upload(shared_clock).text == "OK"
    assert shared_clock.get("/set?clear=image").text == "OK"
    assert shared_clock.get("/delete?file=/image/photo.jpg").status_code == 404


def test_images_are_erased_at_start(clock):
    upload(clock)
    clock.restart()
    assert "Cleared 1 files" in clock.log()
    assert clock.get("/delete?file=/image/photo.jpg").status_code == 404


@pytest.mark.parametrize("name, directory", [("a.jpg", "/"), ("a.jpg", "/other/"), ("../a.jpg", "/image/"), ("x" * 70, "/image/")])
def test_upload_outside_the_image_directory(shared_clock, name, directory):
    assert upload(shared_clock, name, directory=directory).status_code == 400
    assert shared_clock.running()


def test_upload_larger_than_the_storage(shared_clock):
    free = shared_clock.get("/space.json").json()["free"]
    response = upload(shared_clock, "large.jpg", b"\xff" * (free + 10000))
    assert (response.status_code, response.text) == (400, "the storage is full")
    assert shared_clock.get("/delete?file=/image/large.jpg").status_code == 404
    assert upload(shared_clock).text == "OK"


# ---------- other websites ----------


@pytest.mark.parametrize(
    "method, path",
    [
        ("get", "/set?brt=1"),
        ("get", "/delete?file=/image/photo.jpg"),
        ("post", "/api/update"),
        ("post", "/factoryreset"),
        ("post", "/reconfigurewifi"),
        ("post", "/connect"),
    ],
)
@pytest.mark.parametrize("headers", [{"Origin": "http://evil.example"}, {"Referer": "http://evil.example/"}, {"Origin": "null"}])
def test_request_from_another_website_is_refused(shared_clock, method, path, headers):
    assert getattr(shared_clock, method)(path, headers=headers).status_code == 403
    assert shared_clock.running()


def test_uploads_from_another_website_are_refused(shared_clock):
    assert upload(shared_clock, "evil.jpg", headers=OTHER_SITE).status_code == 403
    assert shared_clock.get("/delete?file=/image/evil.jpg").status_code == 404
    assert shared_clock.post("/update", files={"update": ("firmware.bin", FIRMWARE)}, headers=OTHER_SITE).status_code == 403
    assert shared_clock.running()


def test_own_page_and_scripts_are_accepted(shared_clock):
    own = {"Origin": shared_clock.url, "Referer": shared_clock.url + "/"}
    assert shared_clock.get("/set?brt=60", headers=own).text == "OK"
    assert shared_clock.get("/set?brt=61").text == "OK"


@pytest.mark.parametrize("path", ["/factoryreset", "/reconfigurewifi", "/connect?ssid=x"])
def test_a_link_cannot_reset_the_clock(shared_clock, path):
    assert shared_clock.get(path).status_code == 405


# ---------- firmware update ----------


def test_update_without_a_file_does_not_restart(shared_clock):
    assert shared_clock.post("/update").status_code == 400
    assert shared_clock.running()


def test_update_with_something_else_than_firmware(shared_clock):
    response = shared_clock.post("/update", files={"update": ("photo.jpg", JPEG * 500)})
    assert (response.status_code, response.text) == (400, "FAIL: this is not a firmware file")
    assert shared_clock.running()


def test_update_after_an_interrupted_update(clock):
    with socket.create_connection(("127.0.0.1", clock.port)) as connection:
        connection.sendall(
            b"POST /update HTTP/1.1\r\nHost: clock\r\nContent-Type: multipart/form-data; boundary=XX\r\n"
            b'Content-Length: 100000\r\n\r\n--XX\r\nContent-Disposition: form-data; name="update"; filename="f.bin"\r\n'
            b"Content-Type: application/octet-stream\r\n\r\n" + FIRMWARE
        )
    wait_until(lambda: "connection lost" in clock.log())
    assert clock.post("/update", files={"update": ("firmware.bin", FIRMWARE)}).text == "OK - Rebooting..."
    assert clock.restarted_itself()


# ---------- reset ----------


def test_factory_reset(clock):
    clock.get("/set?brt=20")
    assert clock.post("/factoryreset").status_code == 200
    assert clock.restarted_itself()
    assert "[wifimanager] reset" in clock.log() and "[esp] eraseConfig" in clock.log()
    clock.start()
    assert clock.get("/app.json").json()["brt"] == 70


def test_five_quick_power_cycles_reset_the_settings(clock):
    clock.get("/set?brt=20")
    clock.stop()
    for _ in range(4):
        clock.start(wait=False)
        wait_until(lambda: "Power cycle count" in clock.log())
        clock.cut_power()
    clock.start(wait=False)
    assert clock.restarted_itself()
    assert "Factory Reset" in clock.screen()
    clock.start()
    assert clock.get("/app.json").json()["brt"] == 70


def test_log_has_no_line_for_every_second(shared_clock):
    before = shared_clock.get("/log").text
    time = shown_time(shared_clock)
    wait_until(lambda: shown_time(shared_clock) != time)
    assert "Setup complete" in shared_clock.log()
    assert shared_clock.get("/log").text == before
