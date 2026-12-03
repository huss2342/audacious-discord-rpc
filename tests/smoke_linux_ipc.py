#!/usr/bin/env python3
"""Verify Audacious publishes Discord activity while playing a generated tone."""

import argparse
import json
import os
from pathlib import Path
import socket
import struct
import subprocess
import sys
import tempfile
import time


FRAME_HEADER = struct.Struct("<II")
TIMEOUT = 15
TONE = "tone://440"


def read_exact(connection, size, deadline):
    data = bytearray()
    while len(data) < size:
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            raise TimeoutError("Timed out reading a Discord IPC frame")
        connection.settimeout(remaining)
        chunk = connection.recv(size - len(data))
        if not chunk:
            raise RuntimeError("Audacious disconnected before sending the expected IPC frame")
        data.extend(chunk)
    return data


def read_frame(connection, deadline):
    header = read_exact(connection, FRAME_HEADER.size, deadline)
    opcode, size = FRAME_HEADER.unpack(header)
    if size > 64 * 1024:
        raise RuntimeError(f"Unexpected Discord IPC frame size: {size}")
    return opcode, json.loads(read_exact(connection, size, deadline))


def send_frame(connection, opcode, packet):
    payload = json.dumps(packet).encode()
    connection.sendall(FRAME_HEADER.pack(opcode, len(payload)) + payload)


def wait_for_audacious(listener, process, deadline):
    listener.settimeout(0.2)
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError(f"Audacious exited before connecting: {process.returncode}")
        try:
            return listener.accept()[0]
        except TimeoutError:
            continue
    raise TimeoutError("Audacious never connected to the Discord IPC fixture")


def verify_activity(connection, deadline):
    opcode, handshake = read_frame(connection, deadline)
    if opcode != 0 or handshake.get("v") != 1 or not handshake.get("client_id"):
        raise RuntimeError(f"Invalid Discord IPC handshake: {handshake}")

    send_frame(connection, 1, {
        "cmd": "DISPATCH",
        "evt": "READY",
        "data": {"user": {"id": "1", "username": "fixture", "discriminator": "0"}},
    })

    while True:
        opcode, packet = read_frame(connection, deadline)
        if opcode != 1 or packet.get("cmd") != "SET_ACTIVITY":
            continue
        activity = packet.get("args", {}).get("activity")
        if not activity:
            continue
        title = activity.get("details", "")
        if activity.get("type") != 2 or not all(
            fragment in title for fragment in ("Tone Generator", "440.0 Hz")
        ):
            raise RuntimeError(f"Unexpected activity for {TONE}: {activity}")
        return


def verify_activity_cleared(connection, deadline):
    while True:
        opcode, packet = read_frame(connection, deadline)
        if opcode == 1 and packet.get("cmd") == "SET_ACTIVITY":
            args = packet.get("args", {})
            if "pid" in args and args.get("activity") is None:
                return


def stop_audacious(process):
    if process.poll() is None:
        process.terminate()
    try:
        return process.wait(timeout=5)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait()
        raise RuntimeError("Audacious did not shut down within five seconds") from None


def smoke_test(audacious, plugin):
    # Keep the Unix socket path short, even when TMPDIR points into a deep tree.
    with tempfile.TemporaryDirectory(prefix="audrpc-", dir="/tmp") as directory:
        root = Path(directory)
        config = root / "audacious"
        config.mkdir()
        # A stale registry entry preserves enabled status while forcing a rescan.
        (config / "plugin-registry").write_text(
            f"format 11\ngeneral {plugin}\nstamp 0\nenabled 1\n", encoding="utf-8"
        )
        env = dict(
            os.environ,
            XDG_CONFIG_HOME=directory,
            XDG_RUNTIME_DIR=directory,
            SDL_AUDIODRIVER="dummy",
            SDL_AUDIO_DRIVER="dummy",
            LC_ALL="C",
        )

        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as listener, \
                tempfile.TemporaryFile(mode="w+") as log:
            listener.bind(str(root / "discord-ipc-0"))
            listener.listen(1)
            process = subprocess.Popen(
                [audacious, "--headless", "--verbose", TONE],
                env=env, stdout=log, stderr=subprocess.STDOUT,
            )
            try:
                deadline = time.monotonic() + TIMEOUT
                with wait_for_audacious(listener, process, deadline) as connection:
                    verify_activity(connection, deadline)
                    code = stop_audacious(process)
                    if code != 0:
                        raise RuntimeError(f"Audacious failed during shutdown: {code}")
                    verify_activity_cleared(connection, time.monotonic() + 5)
            except Exception:
                if process.poll() is None:
                    process.kill()
                    process.wait()
                log.seek(0)
                print(log.read(), file=sys.stderr, end="")
                raise

    print("Audacious published Listening activity for a generated tone and cleared it on exit.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("audacious")
    parser.add_argument("plugin")
    args = parser.parse_args()
    smoke_test(args.audacious, args.plugin)


if __name__ == "__main__":
    main()
