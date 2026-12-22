"""The control page in a real browser, served by the firmware itself."""

import pytest
from axe_playwright_python.sync_playwright import Axe
from playwright.sync_api import expect, sync_playwright

JPEG = b"\xff\xd8\xff\xe0 not a real picture"


@pytest.fixture(scope="module")
def browser():
    with sync_playwright() as playwright:
        browser = playwright.chromium.launch()
        yield browser
        browser.close()


@pytest.fixture(params=[(375, 812), (1440, 900)], ids=["phone", "desktop"])
def page(shared_clock, browser, request):
    page = browser.new_page(viewport={"width": request.param[0], "height": request.param[1]})
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.goto(shared_clock.url)
    expect(page.locator("#firmwareVersion")).to_have_text("dev")
    yield page
    page.close()
    assert not errors


def test_layout_and_accessibility(page):
    page.evaluate("document.querySelector('#wifiForm').hidden = false")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    result = Axe().run(page)
    assert result.violations_count == 0, result.generate_report()


def test_settings(page, shared_clock):
    page.get_by_label("Brightness").fill("42")
    page.get_by_role("button", name="Set brightness").click()
    expect(page.get_by_role("status")).to_have_text("Brightness set")
    page.get_by_label("GMT offset").fill("7200")
    page.get_by_role("button", name="Set timezone").click()
    expect(page.get_by_role("status")).to_have_text("Timezone set")
    page.reload()
    expect(page.get_by_label("Brightness")).to_have_value("42")
    assert shared_clock.get("/app.json").json()["gmtOffset"] == 7200


def test_upload_and_show_an_image(page, shared_clock):
    page.get_by_label("JPEG image").set_input_files(
        {"name": "a very long name of a holiday photo.jpg", "mimeType": "image/jpeg", "buffer": JPEG}
    )
    page.get_by_role("button", name="Upload and show").click()
    expect(page.get_by_role("status")).to_have_text("Image shown")
    assert shared_clock.get("/app.json").json()["img"] == "/image/upload.jpg"
    page.get_by_label("Show an uploaded image").fill("/image/none & other.jpg")
    page.get_by_role("button", name="Show image").click()
    expect(page.get_by_role("status")).to_have_text("Failed: img not found")


def test_choose_a_network(page):
    # The emulator has no radio, so the answers come from here
    networks = [
        {"ssid": 'Caf\u00e9 "Noord"', "rssi": -70, "encryption": 4},
        {"ssid": "Near", "rssi": -40, "encryption": 7},
        {"ssid": "", "rssi": -30, "encryption": 4},
    ]
    page.route("**/scan", lambda route: route.fulfill(json=networks))
    sent = []
    page.route("**/connect", lambda route: (sent.append((route.request.method, route.request.post_data)), route.fulfill(body="ok")))
    page.get_by_role("button", name="Scan networks").click()
    expect(page.get_by_label("Network", exact=True)).to_have_value("Near")
    page.get_by_label("Network", exact=True).select_option('Caf\u00e9 "Noord"')
    page.get_by_label("Password").fill("a&b=c")
    page.get_by_role("button", name="Connect").click()
    expect(page.get_by_role("status")).to_contain_text("is connecting")
    assert sent == [("POST", "ssid=Caf%C3%A9+%22Noord%22&password=a%26b%3Dc")]


def test_factory_reset_asks_first(page, shared_clock):
    page.once("dialog", lambda dialog: dialog.dismiss())
    page.get_by_role("button", name="Factory reset").click()
    assert shared_clock.running()


def test_update_page(page, shared_clock):
    page.get_by_role("link", name="Firmware update").click()
    page.get_by_label("Firmware file").set_input_files({"name": "x.bin", "mimeType": "application/octet-stream", "buffer": JPEG * 500})
    page.get_by_role("button", name="Update firmware").click()
    expect(page.locator("body")).to_contain_text("FAIL")
    assert shared_clock.running()
