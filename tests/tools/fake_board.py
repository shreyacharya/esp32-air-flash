"""A fake board that speaks the esp32-air-flash HTTP contract, for testing push.py."""
import json
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer


class FakeBoard:
    """Switches: token, fail_status, reboot_delay_s, version_after_reboot, state_after_reboot."""

    def __init__(self, version="0.1.2", token="secret"):
        self.version = version
        self.partition = "ota_0"
        self.state = "valid"
        self.token = token
        self.fail_status = None          # e.g. 400: reject every upload with this code
        self.reboot_delay_s = 0.3
        self.version_after_reboot = None  # None: the version the PC expects is not known here
        self.state_after_reboot = "valid"
        self.same_slot_after_reboot = False   # True: the bootloader went back to the old slot
        self.boot_time = time.monotonic() - 100.0   # has been up 100 s
        self.down_until = 0.0
        self.uploads = []
        self._server = ThreadingHTTPServer(("127.0.0.1", 0), self._handler())
        self._thread = threading.Thread(target=self._server.serve_forever, daemon=True)

    @property
    def host(self):
        return f"127.0.0.1:{self._server.server_address[1]}"

    def __enter__(self):
        self._thread.start()
        return self

    def __exit__(self, *exc):
        self._server.shutdown()
        self._server.server_close()

    def _reboot(self):
        now = time.monotonic()
        self.down_until = now + self.reboot_delay_s
        self.boot_time = self.down_until
        if self.version_after_reboot is not None:
            self.version = self.version_after_reboot
        if not self.same_slot_after_reboot:
            self.partition = "ota_1" if self.partition == "ota_0" else "ota_0"
        self.state = self.state_after_reboot

    def _handler(self):
        board = self

        class Handler(BaseHTTPRequestHandler):
            def log_message(self, *args):
                pass

            def _down(self):
                if time.monotonic() < board.down_until:
                    self.close_connection = True
                    self.connection.close()   # looks like a board that is restarting
                    return True
                return False

            def _json(self, status, body):
                data = json.dumps(body).encode()
                self.send_response(status)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)

            def do_GET(self):
                if self._down():
                    return
                if self.path != "/version":
                    self._json(404, {"ok": False})
                    return
                self._json(200, {
                    "project": "esp32-air-flash",
                    "version": board.version,
                    "partition": board.partition,
                    "state": board.state,
                    "uptime_s": int(time.monotonic() - board.boot_time),
                })

            def do_POST(self):
                if self._down():
                    return
                length = int(self.headers.get("Content-Length", "0"))
                body = self.rfile.read(length)
                if self.headers.get("X-OTA-Token") != board.token:
                    self._json(401, {"ok": False, "error": "bad token"})
                    return
                if board.fail_status is not None:
                    self._json(board.fail_status, {"ok": False, "error": "not an esp32-air-flash image for this chip"})
                    return
                board.uploads.append(body)
                self._json(200, {"ok": True, "bytes": len(body), "ms": 10})
                board._reboot()

        return Handler
