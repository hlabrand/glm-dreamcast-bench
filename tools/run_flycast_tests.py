#!/usr/bin/env python3
import errno
import os
import pty
import re
import selectors
import signal
import subprocess
import sys
import time

PASS_RE = re.compile(r"\[GLM_DC_PASS\]")
FAIL_RE = re.compile(r"\[GLM_DC_FAIL(?:\s+rc=(-?\d+))?\]")
CRASH_RE = re.compile(r"(Unhandled exception|kernel panic|arch_abort|Assertion .* failed)", re.I)

def kill_pgrp(proc):
    try:
        pgid = os.getpgid(proc.pid)
    except ProcessLookupError:
        return
    for sig, wait_s in ((signal.SIGTERM, 0.5), (signal.SIGKILL, 0.2)):
        try:
            os.killpg(pgid, sig)
        except ProcessLookupError:
            return
        deadline = time.monotonic() + wait_s
        while time.monotonic() < deadline:
            if proc.poll() is not None:
                return
            time.sleep(0.02)

def run_one(flycast_bin, elf_path, timeout_s=25.0):
    cmd = [
        flycast_bin,
        "-config", "config:Dynarec.Enabled=no",
        "-config", "config:Debug.SerialConsoleEnabled=yes",
        os.path.abspath(elf_path),
    ]
    master_fd, slave_fd = pty.openpty()
    t0 = time.monotonic()
    proc = subprocess.Popen(
        cmd,
        stdin=subprocess.DEVNULL,
        stdout=slave_fd,
        stderr=slave_fd,
        close_fds=True,
        start_new_session=True,
    )
    os.close(slave_fd)

    log_lines = []
    status = "TIMEOUT"
    detail = ""
    sel = selectors.DefaultSelector()
    sel.register(master_fd, selectors.EVENT_READ)

    try:
        buf = ""
        while True:
            remaining = timeout_s - (time.monotonic() - t0)
            if remaining <= 0:
                break
            events = sel.select(timeout=min(0.25, remaining))
            if not events:
                if proc.poll() is not None:
                    status = "EXITED_NO_MARKER"
                    detail = f"exit={proc.returncode}"
                    break
                continue
            try:
                chunk = os.read(master_fd, 4096)
            except OSError as e:
                if e.errno == errno.EIO:
                    chunk = b""
                else:
                    raise
            if not chunk:
                if proc.poll() is not None:
                    status = "EXITED_NO_MARKER"
                    detail = f"exit={proc.returncode}"
                    break
                continue
            buf += chunk.decode("utf-8", errors="replace")
            while "\n" in buf or "\r" in buf:
                m_sep = re.search(r"[\r\n]+", buf)
                line = buf[:m_sep.start()]
                buf = buf[m_sep.end():]
                if line:
                    log_lines.append(line)
                if PASS_RE.search(line):
                    status = "PASS"
                    break
                m_fail = FAIL_RE.search(line)
                if m_fail:
                    status = "FAIL"
                    detail = f"rc={m_fail.group(1)}"
                    break
                m_crash = CRASH_RE.search(line)
                if m_crash:
                    status = "CRASH"
                    detail = line.strip()
                    break
            if status in ("PASS", "FAIL", "CRASH"):
                break
    finally:
        sel.close()
        kill_pgrp(proc)
        os.close(master_fd)

    return status, detail, time.monotonic() - t0, log_lines

def main():
    flycast_bin = os.environ.get("FLYCAST_BIN", os.path.expanduser("~/.local/bin/flycast"))
    timeout_s = float(os.environ.get("FLYCAST_TIMEOUT", "25"))
    elfs = sys.argv[1:]
    if not elfs:
        print(f"Usage: {sys.argv[0]} <test1.elf> [test2.elf ...]", file=sys.stderr)
        return 2

    passed = 0
    failed = []
    total = len(elfs)
    t_start = time.monotonic()

    for idx, elf in enumerate(elfs, 1):
        name = os.path.basename(elf)
        status, detail, dt, logs = run_one(flycast_bin, elf, timeout_s)
        if status == "PASS":
            passed += 1
            print(f"[{idx:3d}/{total:3d}] PASS  {name:<44s} ({dt:.2f}s)", flush=True)
        else:
            extra = f" ({detail})" if detail else ""
            print(f"[{idx:3d}/{total:3d}] {status:<5s} {name:<44s} ({dt:.2f}s){extra}", flush=True)
            for l in logs[-20:]:
                print(f"    | {l}", flush=True)
            failed.append((name, status, detail))

    print(f"\nSummary: {passed}/{total} passed, {len(failed)} failed in {time.monotonic() - t_start:.1f}s")
    return 1 if failed else 0

if __name__ == "__main__":
    sys.exit(main())