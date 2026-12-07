"""Run the A1 pages against a local, in-memory device simulator."""

import argparse
from copy import deepcopy
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
from threading import Lock
import time
from urllib.parse import parse_qs, urlsplit
from zipfile import ZIP_DEFLATED, ZipFile

UI = Path(__file__).resolve().parent / "ui"
if not UI.is_dir():
    UI = Path(__file__).resolve().parents[2] / "a1" / "web" / "ui"

PAGES = {"/": "control.html", "/control.html": "control.html", "/setup.html": "setup.html"}
PRESET_SPEED = {1: 50, 2: 20, 3: 35, 4: 60, 5: 85, 6: 100}


class Device:
    """Store shared state for browser interactions until the simulator exits."""

    def __init__(self, sensor):
        temperature, humidity = (24.6, 53.0) if sensor in ("ok", "stale") else (None, None)
        self.state = dict(
            mac="020000000001", ip="127.0.0.1", ver="1.12", boot_id="preview-0", ssid="A1 Preview",
            softap=0, power=1, speed=60, mode=4, led=1, led_mode=1,
            led_hue=200, led_bright=80, lock=0, rpm=750, filter=126000, total=144000, filter_life=800, filter_equiv=88200, filter_migrated=1,
            night_en=0, night_on=1320, night_off=420, cd_action=0,
            task=[dict(h=7, m=30, r=127, a=1, on=0) for _ in range(5)],
            dht11=dict(status=sensor, temperature=temperature, humidity=humidity),
        )
        self.broker = dict(ok=1, host="broker.local", port=1883, user="a1",
                           configured=1, connected=1, has_password=1)
        self.manual_speed = 45
        self.countdown_end = 0
        self.history = [
            None if hour in (5, 12) else [230 + (hour * 7) % 31, 490 + (hour * 13) % 79]
            for hour in range(24)
        ] if temperature is not None else [None] * 24

    def set_power(self, enabled):
        """Apply explicit power changes, including LED shutdown."""
        self.state["power"] = int(bool(enabled))
        if not enabled:
            self.state["led"] = 0

    def get(self, path, query):
        """Apply a GET operation, then return the matching firmware response shape."""
        state = self.state

        def number(key, default):
            return int(query.get(key, [default])[0])

        if path == "/api/mqtt":
            return self.broker
        if path == "/api/dht11/history":
            return self.history
        if path == "/api/wifi/scan":
            if number("start", 0):
                return dict(scanning=1, aps=[])
            return dict(scanning=0, aps=[
                dict(ssid="A1 Preview", rssi=-42, security=5),
                dict(ssid="Guest WiFi", rssi=-67, security=0),
            ])
        if path == "/api/wifi/status":
            return dict(configured=1, connected=1, ip=state["ip"], ssid=state["ssid"], softap=0)
        if path == "/api/wifi/set":
            ssid = query.get("ssid", [""])[0]
            if ssid:
                state["ssid"] = ssid
            return dict(ok=int(bool(ssid)))
        if path == "/api/power":
            if "value" in query:
                self.set_power(number("value", state["power"]))
        elif path == "/api/speed":
            self.manual_speed = number("value", self.manual_speed)
            state["mode"] = 0
            self.set_power(self.manual_speed > 0)
        elif path == "/api/mode":
            mode = number("value", state["mode"])
            state["mode"] = mode
            self.set_power(mode > 0)
        elif path == "/api/led":
            mode = number("mode", state["led_mode"])
            defaults = {1: 80, 7: 60, 8: 65, 9: 65}
            if mode in defaults and mode != state["led_mode"]:
                state["led_mode"] = mode
                state["led_bright"] = defaults[mode]
            hue = number("hue", state["led_hue"])
            if 0 <= hue < 360:
                state["led_hue"] = hue
            for param, field in (("value", "led"),
                                 ("bright", "led_bright"), ("night", "night_en"),
                                 ("n_on", "night_on"), ("n_off", "night_off")):
                state[field] = number(param, state[field])
        elif path == "/api/task":
            index = number("i", -1)
            if 0 <= index < len(state["task"]):
                task = state["task"][index]
                for param, field in (("hour", "h"), ("minute", "m"), ("repeat", "r"),
                                     ("action", "a"), ("on", "on")):
                    task[field] = number(param, task[field])
        elif path == "/api/countdown":
            seconds = number("sec", 0)
            self.countdown_end = time.monotonic() + seconds if seconds > 0 else 0
            state["cd_action"] = number("action", state["cd_action"])
        elif path == "/api/lock":
            state["lock"] = number("value", state["lock"])
        elif path == "/api/filter/reset":
            state.update(filter=0, filter_equiv=0, filter_migrated=0)
        elif path == "/api/filter/rating":
            hours = number("hours", 0)
            if not 100 <= hours <= 5000:
                return dict(ok=0, err="hours")
            state["filter_life"] = hours
        elif path in ("/api/reboot", "/api/factory", "/api/ota"):
            return dict(ok=1)
        elif path != "/api/status":
            return None

        remaining = max(0, int(self.countdown_end - time.monotonic()))
        if self.countdown_end and remaining == 0:
            self.set_power(state["cd_action"])
            self.countdown_end = 0
        state["cd_sec"] = remaining
        if state["power"] and state["mode"] == 2:
            state["led"] = 0
        state["speed"] = PRESET_SPEED.get(state["mode"], self.manual_speed)
        state["rpm"] = state["speed"] * 13 if state["power"] and not state["lock"] else 0
        rated = state["filter_life"] * 3600
        state["filter_remaining"] = max(0, rated - state["filter_equiv"])
        state["filter_percent"] = (state["filter_remaining"] * 100 + rated - 1) // rated
        return state

    def save_broker(self, fields):
        """Apply only fields supplied by the page and keep passwords out of responses."""
        port = fields.get("port", [str(self.broker["port"])])[0]
        if not port.isascii() or not port.isdigit() or not 1 <= int(port) <= 65535:
            return dict(ok=0, err="port")
        for field in ("host", "user"):
            if field in fields:
                self.broker[field] = fields[field][0]
        configured = int(bool(self.broker["host"]))
        self.broker.update(port=int(port), configured=configured, connected=configured)
        if fields.get("clear") == ["1"]:
            self.broker["has_password"] = 0
        elif "pass" in fields:
            self.broker["has_password"] = int(bool(fields["pass"][0]))
        return self.broker


class Handler(BaseHTTPRequestHandler):
    """Serve only the bundled pages and simulated device endpoints on loopback."""

    def log_message(self, format, *args):
        # Wi-Fi configuration can put secrets in the query string.
        pass

    def reply(self, body, content_type):
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def reply_json(self, payload):
        self.reply(json.dumps(payload, ensure_ascii=False).encode("utf-8"),
                   "application/json; charset=utf-8")

    def do_GET(self):
        url = urlsplit(self.path)
        if url.path == "/favicon.ico":
            self.reply((UI / "favicon.ico").read_bytes(), "image/x-icon")
            return
        if url.path == "/purifier.webp":
            self.reply((UI / "purifier.webp").read_bytes(), "image/webp")
            return
        if url.path in PAGES:
            page = UI / PAGES[url.path]
            self.reply(page.read_bytes(), "text/html; charset=utf-8")
            return
        try:
            with self.server.device_lock:
                result = deepcopy(self.server.device.get(url.path, parse_qs(url.query, keep_blank_values=True)))
        except ValueError:
            self.reply_json(dict(ok=0, err="value"))
            return
        if result is None:
            self.send_error(404)
            return
        self.reply_json(result)

    def do_POST(self):
        path = urlsplit(self.path).path
        if path not in ("/api/mqtt", "/api/ota_upload"):
            self.send_error(404)
            return
        try:
            size = int(self.headers.get("Content-Length", "0"))
        except ValueError:
            self.send_error(400)
            return
        limit = 512 if path == "/api/mqtt" else 1024 * 1024
        if not 0 < size <= limit:
            self.send_error(413)
            return
        body = self.rfile.read(size)
        if path == "/api/ota_upload":
            with self.server.device_lock:
                state = self.server.device.state
                boot_number = int(state["boot_id"].split("-")[-1]) + 1
                state["boot_id"] = f"preview-{boot_number}"
            self.reply_json(dict(ok=1, bytes=len(body), reboot=1))
            return
        try:
            fields = parse_qs(body.decode("utf-8"), keep_blank_values=True)
        except UnicodeDecodeError:
            self.send_error(400)
            return
        with self.server.device_lock:
            result = deepcopy(self.server.device.save_broker(fields))
        self.reply_json(result)


def export_pages(output):
    """Zip the editable pages and their local images."""
    with ZipFile(output, "w", ZIP_DEFLATED) as archive:
        for name in ("control.html", "setup.html", "purifier.webp", "favicon.ico"):
            archive.write(UI / name, name)
    print("Exported " + str(output))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--sensor", choices=("ok", "pending", "stale", "failed"), default="ok")
    parser.add_argument("--export", type=Path, help="write only the edited HTML files to a ZIP")
    args = parser.parse_args()
    if args.export is not None:
        export_pages(args.export)
        return
    with ThreadingHTTPServer(("127.0.0.1", args.port), Handler) as server:
        server.device = Device(args.sensor)
        server.device_lock = Lock()
        port = server.server_port
        print(f"Control: http://127.0.0.1:{port}/", flush=True)
        print(f"Wi-Fi setup: http://127.0.0.1:{port}/setup.html", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
