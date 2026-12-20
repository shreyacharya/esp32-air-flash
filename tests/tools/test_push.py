"""push.py against a fake board: success, errors, rollback, timeouts, version bump, token lookup."""
import os
import socket
import sys
import time
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import push  # noqa: E402
from fake_board import FakeBoard  # noqa: E402


@pytest.fixture
def project(tmp_path):
    """A project folder with version.txt and a 1 MB image with an esp32s3 header."""
    (tmp_path / "version.txt").write_text("0.1.3\n")
    image = bytearray(os.urandom(1024 * 1024))
    image[0] = 0xE9
    image[12:14] = (9).to_bytes(2, "little")
    bin_path = tmp_path / "app.bin"
    bin_path.write_bytes(bytes(image))
    return tmp_path, bin_path


def run(project, host, *extra):
    root, bin_path = project
    return push.main(["--host", host, "--no-build", "--bin", str(bin_path), "--project", str(root),
                      "--token", "secret", "--poll", "0.05", *extra])


def test_push_success_reports_version_and_time(project, capsys):
    with FakeBoard() as board:
        board.version_after_reboot = "0.1.3"
        assert run(project, board.host) == 0
        assert len(board.uploads) == 1 and len(board.uploads[0]) == 1024 * 1024
    out = capsys.readouterr().out
    assert "v0.1.3 running on ota_1" in out
    assert "1.0 MB" in out and "KB/s" in out


def test_wrong_token_exit_3_shows_error(project, capsys):
    with FakeBoard(token="other") as board:
        assert run(project, board.host) == 3
    assert "bad token" in capsys.readouterr().err


def test_rejected_image_exit_3(project, capsys):
    with FakeBoard() as board:
        board.fail_status = 400
        assert run(project, board.host) == 3
    assert "not an esp32-air-flash image for this chip" in capsys.readouterr().err


def test_unreachable_host_fails_fast(project, capsys):
    with socket.socket() as s:   # find a port nobody listens on
        s.bind(("127.0.0.1", 0))
        port = s.getsockname()[1]
    start = time.monotonic()
    assert run(project, f"127.0.0.1:{port}") == 2
    assert time.monotonic() - start < 5
    assert "--host" in capsys.readouterr().err


def test_rollback_reported_as_failure(project, capsys):
    with FakeBoard() as board:
        board.version_after_reboot = "0.1.2"   # came back with the old image
        assert run(project, board.host) == 4
    assert "rolled back: still running 0.1.2" in capsys.readouterr().err


def test_rollback_with_same_version_reported_as_failure(project, capsys):
    with FakeBoard(version="0.1.3") as board:   # pushing the same version again, without --bump
        board.same_slot_after_reboot = True       # new image crashed: back on the old slot
        assert run(project, board.host) == 4
    assert "rolled back: still on ota_0" in capsys.readouterr().err


def test_board_not_answering_is_not_called_missing(project, capsys):
    with socket.socket() as s:   # accepts connections, never answers: busy with another upload
        s.bind(("127.0.0.1", 0))
        s.listen(4)
        port = s.getsockname()[1]
        assert run(project, f"127.0.0.1:{port}") == 2
    err = capsys.readouterr().err
    assert "busy or not responding" in err


def test_board_never_returns_exit_5(project, capsys):
    with FakeBoard() as board:
        board.reboot_delay_s = 60
        assert run(project, board.host, "--timeout", "1") == 5
    assert "did not come back" in capsys.readouterr().err


def test_still_on_trial_at_timeout_exit_5(project, capsys):
    with FakeBoard() as board:
        board.version_after_reboot = "0.1.3"
        board.state_after_reboot = "pending"
        assert run(project, board.host, "--timeout", "1") == 5
    assert "on trial" in capsys.readouterr().err


def test_bump_increments_patch(tmp_path):
    version_file = tmp_path / "version.txt"
    version_file.write_text("0.1.9\n")
    assert push.bump_version(version_file) == "0.1.10"
    assert version_file.read_text().strip() == "0.1.10"


def test_token_from_local_sdkconfig(tmp_path, monkeypatch):
    monkeypatch.delenv("AIRFLASH_TOKEN", raising=False)
    (tmp_path / "sdkconfig.defaults.local").write_text(
        'CONFIG_AIRFLASH_WIFI_SSID="net"\nCONFIG_AIRFLASH_OTA_TOKEN="from-file"\n')
    assert push.find_token(None, tmp_path) == "from-file"
    monkeypatch.setenv("AIRFLASH_TOKEN", "from-env")
    assert push.find_token(None, tmp_path) == "from-env"
    assert push.find_token("from-cli", tmp_path) == "from-cli"


def test_no_token_anywhere_is_none(tmp_path, monkeypatch):
    monkeypatch.delenv("AIRFLASH_TOKEN", raising=False)
    assert push.find_token(None, tmp_path) is None
