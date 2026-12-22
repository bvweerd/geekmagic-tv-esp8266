"""Runs the firmware as a Linux program (test/host/build.sh); see CONTRIBUTING.md."""

import itertools
import subprocess
import time
from pathlib import Path

import pytest
import requests

BINARY = Path(__file__).parent / "host" / "build" / "smartclock"
port_shifts = itertools.count(20000, 100)  # The emulator adds this to every port: the web server is on 20080


def wait_until(condition, seconds=10):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if result := condition():
            return result
        time.sleep(0.1)
    raise AssertionError(f"not true after {seconds} s")


class Clock:
    """One clock: the directory holds its settings (EEPROM) and files, which survive a restart."""

    def __init__(self, directory):
        self.port_shift = next(port_shifts)
        self.port = self.port_shift + 80
        self.url = f"http://127.0.0.1:{self.port}"
        self.directory = directory
        self.process = None
        self.log_file = directory / "log.txt"

    def start(self, wait=True):
        with open(self.log_file, "w") as log:
            self.process = subprocess.Popen(
                [BINARY.resolve(), "-s", str(self.port_shift), "-P", self.directory],
                cwd=self.directory,
                stdin=subprocess.DEVNULL,
                stdout=log,
                stderr=log,
            )
        if wait:
            wait_until(lambda: not self.running() or "Setup complete" in self.log(), 40)
            assert self.running(), self.log()
        return self

    def stop(self):
        if self.running():
            self.process.terminate()
            try:
                self.process.wait(10)
            except subprocess.TimeoutExpired:
                self.process.kill()
                raise

    def cut_power(self):
        self.process.kill()
        self.process.wait(10)

    def restart(self):
        self.stop()
        return self.start()

    def running(self):
        return self.process is not None and self.process.poll() is None

    def restarted_itself(self):
        """ESP.restart() ends the program."""
        wait_until(lambda: not self.running(), 15)
        return self.process.returncode == 0

    def log(self):
        return self.log_file.read_text(errors="replace")

    def screen(self):
        """What was drawn since the screen was last empty, without repetitions."""
        lines = [x[6:] for x in self.log().splitlines() if x.startswith("[tft] ")]
        last_clear = max((i for i, x in enumerate(lines) if x.startswith("clear")), default=-1)
        return [x.split(" ", 1)[1] for x in lines[last_clear + 1 :]]

    def get(self, path, **kwargs):
        return requests.get(self.url + path, timeout=10, **kwargs)

    def post(self, path, **kwargs):
        return requests.post(self.url + path, timeout=10, **kwargs)


@pytest.fixture
def clock(tmp_path):
    clock = Clock(tmp_path).start()
    yield clock
    clock.stop()


@pytest.fixture(scope="module")
def shared_clock(tmp_path_factory):
    """For tests that leave the clock usable: a start takes about ten seconds."""
    clock = Clock(tmp_path_factory.mktemp("clock")).start()
    yield clock
    clock.stop()
