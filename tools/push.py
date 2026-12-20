#!/usr/bin/env python3
"""Build, upload and verify esp32-air-flash firmware over Wi-Fi.

    python tools/push.py --bump            # bump the patch version, build, push, verify

Exit codes: 0 new version running and valid, 2 board not found, 3 upload rejected,
4 rolled back or wrong version, 5 board did not come back (or stayed on trial).
Needs only the Python standard library; run it from an ESP-IDF terminal so idf.py is found.
"""
from __future__ import annotations

import argparse
import http.client
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

DEFAULT_HOST = "esp32-ota.local"
CONNECT_TIMEOUT_S = 2.0
EXIT_OK, EXIT_NOT_FOUND, EXIT_REJECTED, EXIT_ROLLED_BACK, EXIT_NO_RETURN = 0, 2, 3, 4, 5


class BoardUnreachable(Exception):
    """No HTTP answer from the board."""

    def __init__(self, message: str, timed_out: bool = False):
        super().__init__(message)
        self.timed_out = timed_out   # connected but no answer: busy, not missing


def bump_version(version_file: Path) -> str:
    """Increase the patch number in version.txt and return the new version."""
    major, minor, patch = version_file.read_text().strip().split(".")
    new = f"{major}.{minor}.{int(patch) + 1}"
    version_file.write_text(new + "\n")
    return new


def find_token(cli_token: str | None, project: Path) -> str | None:
    """--token, else $AIRFLASH_TOKEN, else CONFIG_AIRFLASH_OTA_TOKEN in sdkconfig.defaults.local."""
    if cli_token:
        return cli_token
    if os.environ.get("AIRFLASH_TOKEN"):
        return os.environ["AIRFLASH_TOKEN"]
    local = project / "sdkconfig.defaults.local"
    if local.exists():
        match = re.search(r'^CONFIG_AIRFLASH_OTA_TOKEN="(.*)"\s*$', local.read_text(), re.MULTILINE)
        if match and match.group(1):
            return match.group(1)
    return None


def _request(host: str, method: str, path: str, body: bytes | None = None,
             headers: dict | None = None, timeout: float = CONNECT_TIMEOUT_S) -> tuple[int, dict]:
    conn = http.client.HTTPConnection(host, timeout=timeout)
    try:
        conn.connect()
    except (OSError, http.client.HTTPException) as exc:
        conn.close()
        raise BoardUnreachable(str(exc)) from exc   # nobody there
    try:
        conn.request(method, path, body=body, headers=headers or {})
        response = conn.getresponse()
        data = response.read()
    except TimeoutError as exc:   # connected, but no answer: the board is busy
        raise BoardUnreachable(str(exc), timed_out=True) from exc
    except (OSError, http.client.HTTPException) as exc:
        raise BoardUnreachable(str(exc)) from exc
    finally:
        conn.close()
    try:
        return response.status, json.loads(data or b"{}")
    except ValueError:
        return response.status, {"error": data.decode(errors="replace")[:200]}


def get_version(host: str) -> dict:
    status, info = _request(host, "GET", "/version")
    if status != 200:
        raise BoardUnreachable(f"/version answered {status}")
    return info


def upload(host: str, image: bytes, token: str) -> tuple[int, dict]:
    headers = {"X-OTA-Token": token, "Content-Type": "application/octet-stream",
               "Content-Length": str(len(image))}
    return _request(host, "POST", "/update", image, headers, timeout=60.0)


def wait_for_new_boot(host: str, uptime_before: int, upload_s: float, timeout_s: float,
                      poll_s: float, expected: str, old_slot: str | None) -> tuple[int, str]:
    """Poll /version until the board has restarted and settled. Returns (exit code, message)."""
    deadline = time.monotonic() + timeout_s
    went_away = False
    last: dict | None = None
    while time.monotonic() < deadline:
        try:
            info = get_version(host)
        except BoardUnreachable:
            went_away = True
            time.sleep(poll_s)
            continue
        restarted = went_away or info.get("uptime_s", 0) < uptime_before + upload_s - 1
        if restarted:
            last = info
            if info.get("version") != expected:
                return EXIT_ROLLED_BACK, f"rolled back: still running {info.get('version')}"
            if old_slot is not None and info.get("partition") == old_slot:
                return EXIT_ROLLED_BACK, f"rolled back: still on {old_slot} (the new image did not start)"
            if info.get("state") == "valid":
                return EXIT_OK, ""
        time.sleep(poll_s)
    if last is not None and last.get("state") == "pending":
        return EXIT_NO_RETURN, f"v{expected} is still on trial after {timeout_s:g} s (not marked valid)"
    return EXIT_NO_RETURN, f"board did not come back within {timeout_s:g} s"


def build(project: Path, target: str) -> float:
    start = time.monotonic()
    build_dir = f"build/{target}"
    cmd = ["idf.py", "-B", build_dir, "-D", f"SDKCONFIG={build_dir}/sdkconfig", "-D", f"IDF_TARGET={target}", "build"]
    result = subprocess.run(cmd, cwd=project, shell=(os.name == "nt"))
    if result.returncode != 0:
        raise SystemExit("build failed")
    return time.monotonic() - start


def parse_args(argv: list[str] | None) -> argparse.Namespace:
    root = Path(__file__).resolve().parents[1]
    p = argparse.ArgumentParser(description="Push firmware to an esp32-air-flash board over Wi-Fi.")
    p.add_argument("--host", default=DEFAULT_HOST, help="board name or IP[:port] (default %(default)s)")
    p.add_argument("--bump", action="store_true", help="increase the patch version before building")
    p.add_argument("--no-build", action="store_true", help="push the existing image")
    p.add_argument("--target", default="esp32s3", help="IDF target (default %(default)s)")
    p.add_argument("--bin", type=Path, help="image to push (default build/<target>/esp32-air-flash.bin)")
    p.add_argument("--token", help="upload token (default $AIRFLASH_TOKEN or sdkconfig.defaults.local)")
    p.add_argument("--timeout", type=float, default=45.0, help="seconds to wait for the new version (default %(default)s)")
    p.add_argument("--project", type=Path, default=root, help=argparse.SUPPRESS)
    p.add_argument("--poll", type=float, default=0.25, help=argparse.SUPPRESS)
    return p.parse_args(argv)


def fail(code: int, message: str) -> int:
    print(f"push: {message}", file=sys.stderr)
    return code


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    project = args.project
    token = find_token(args.token, project)
    if token is None:
        return fail(EXIT_REJECTED, "no upload token: use --token, $AIRFLASH_TOKEN or sdkconfig.defaults.local")

    try:
        before = get_version(args.host)
    except BoardUnreachable as exc:
        if exc.timed_out:
            return fail(EXIT_NOT_FOUND, f"board at {args.host} is busy or not responding "
                                        "(another upload running?); try again in a few seconds")
        return fail(EXIT_NOT_FOUND, f"board not found at {args.host}; is it on Wi-Fi? try --host <ip>")

    version_file = project / "version.txt"
    expected = bump_version(version_file) if args.bump else version_file.read_text().strip()
    build_s = 0.0 if args.no_build else build(project, args.target)
    bin_path = args.bin or project / "build" / args.target / "esp32-air-flash.bin"
    image = bin_path.read_bytes()

    print(f"pushing v{expected} ({len(image) / 1048576:.1f} MB) to {args.host}, "
          f"running v{before.get('version')} on {before.get('partition')}")
    start = time.monotonic()
    try:
        status, reply = upload(args.host, image, token)
    except BoardUnreachable as exc:
        return fail(EXIT_NOT_FOUND, f"upload interrupted: {exc}")
    upload_s = time.monotonic() - start
    if status != 200:
        return fail(EXIT_REJECTED, f"board refused the upload ({status}): {reply.get('error', 'no reason given')}")

    code, message = wait_for_new_boot(args.host, int(before.get("uptime_s", 0)), upload_s,
                                      args.timeout, args.poll, expected, before.get("partition"))
    if code != EXIT_OK:
        return fail(code, message)
    total_s = time.monotonic() - start
    info = get_version(args.host)
    rate = len(image) / 1024 / upload_s if upload_s > 0 else 0.0
    build_note = f"; build {build_s:.1f} s" if build_s else ""
    print(f"v{expected} running on {info.get('partition')} — {total_s:.1f} s "
          f"(upload {upload_s:.1f} s, {len(image) / 1048576:.1f} MB, {rate:.0f} KB/s{build_note})")
    return EXIT_OK


if __name__ == "__main__":
    sys.exit(main())
