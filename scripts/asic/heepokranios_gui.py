#!/usr/bin/env python3
# Copyright 2026 EPFL contributors
# SPDX-License-Identifier: Apache-2.0
#
# File: heepokranios_gui.py
# Description: Small board-control GUI for HEEPokranios.
#   Connect -> make board_freq + make jtag_open GUI_SERIAL=1 (headless OpenOCD) + open the UART
#   Build & Run -> make jtag_build PROJECT=<app> (always a clean rebuild) + make jtag_run GUI_MODE=1 (load, start, detach)
#   Pause/Resume, Restart -> OpenOCD Tcl port: halt / resume, and `reset halt; reg pc 0x180; resume`
#                            (the same as gdb's `monitor ...` and the `restart` macro in scripts/asic/gdbInit)
#   Close   -> close the UART + make jtag_close (also done when the window is closed)
# Launch with `make gui` from the repo root (inside the heepokranios conda env).

import json
import os
import queue
import re
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time
import tkinter as tk
from tkinter import ttk

try:
    import serial  # pyserial (installed together with pyftdi)
except ImportError:  # the GUI still works for build/run without it
    serial = None

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
APPS_DIR = os.path.join(ROOT, "sw", "applications")
OPENOCD_LOG = os.path.join(ROOT, ".openocd.log")
OPENOCD_PID = os.path.join(ROOT, ".openocd.pid")
UART_LOG = os.path.join(ROOT, "uart.log")
OCD_TCL_PORT = 6666
BOOT_PC = "0x180"  # entry point used by scripts/asic/gdbInit
STATE_FILE = os.path.join(ROOT, ".private", "gui_state.json")  # remembers the last app run (git-ignored)
LOCK_FILE = os.path.join(tempfile.gettempdir(), "heepokranios_gui.pid")
MAX_LINES = 5000

RE_ANSI = re.compile(r"\x1b\[[0-9;]*[A-Za-z]")
# Control chars to drop from UART text (keeps \t, \n and ESC for ANSI codes). x-heep's
# _writestr() also sends the '\0' terminator, and Tk does not draw a line after a NUL.
RE_CTRL = re.compile(r"[\x00-\x08\x0b-\x1a\x1c-\x1f\x7f]")
RE_ERROR = re.compile(r"error|fail|fatal|cannot|refused|not found|no such|✗|abort", re.I)
RE_WARN = re.compile(r"warn", re.I)
RE_OK = re.compile(r"✅|success|listening on port 3333|\bok\b|\bpass(ed)?\b|✓|done", re.I)

COLORS = {
    "bg": "#1e1f22",
    "fg": "#d4d4d4",
    "error": "#ff6b6b",
    "warn": "#ffb454",
    "ok": "#7ee787",
    "cmd": "#79c0ff",
    "dim": "#8b949e",
}
STATE_COLORS = {"off": "#8b949e", "busy": "#ffb454", "ok": "#2ea043", "error": "#e5534b"}


def makefile_default(var, fallback):
    """Read `VAR ?= value` / `VAR = value` from the root makefile."""
    try:
        with open(os.path.join(ROOT, "makefile")) as f:
            for line in f:
                m = re.match(rf"^{var}\s*\??=\s*(\S+)", line)
                if m:
                    return m.group(1)
    except OSError:
        pass
    return fallback


def find_apps():
    apps = []
    for dirpath, _, files in os.walk(APPS_DIR):
        if "main.c" in files:
            apps.append(os.path.relpath(dirpath, APPS_DIR))
    order = lambda a: (a != "hello_from_heepokranios", not a.startswith("bringup/"), a.lower())
    return sorted(apps, key=order)


def app_tree(apps):
    """Nest 'a/b/c' paths into {'a': {'b': {'c': 'a/b/c'}}}; leaves are the full app path."""
    tree = {}
    for app in apps:
        node = tree
        *dirs, leaf = app.split("/")
        for d in dirs:
            node = node.setdefault(d, {})
        node[leaf] = app
    return tree


def load_state():
    try:
        with open(STATE_FILE) as f:
            return json.load(f)
    except (OSError, ValueError):
        return {}


def save_state(**kw):
    state = {**load_state(), **kw}
    try:
        os.makedirs(os.path.dirname(STATE_FILE), exist_ok=True)
        with open(STATE_FILE, "w") as f:
            json.dump(state, f, indent=2)
    except OSError:
        pass


def pid_alive(path):
    try:
        with open(path) as f:
            pid = int(f.read().strip())
        os.kill(pid, 0)
        return True
    except (OSError, ValueError):
        return False


def single_instance():
    try:
        with open(LOCK_FILE) as f:
            os.kill(int(f.read().strip()), 0)
        print("HEEPokranios GUI is already running.")
        sys.exit(0)
    except (OSError, ValueError):
        pass
    with open(LOCK_FILE, "w") as f:
        f.write(str(os.getpid()))


class Console(ttk.Frame):
    """Read-only text console with per-line colour highlighting."""

    def __init__(self, master, title, height):
        super().__init__(master)
        head = ttk.Frame(self)
        head.pack(fill="x")
        ttk.Label(head, text=title, font=("TkDefaultFont", 9, "bold")).pack(side="left")
        self.dot = tk.Label(head, text="●", fg=STATE_COLORS["off"])
        self.dot.pack(side="left", padx=(8, 2))
        self.state = ttk.Label(head, text="disconnected")
        self.state.pack(side="left")
        ttk.Button(head, text="Clear", width=6, command=self.clear).pack(side="right")

        body = ttk.Frame(self)
        body.pack(fill="both", expand=True)
        self.text = tk.Text(
            body,
            height=height,
            bg=COLORS["bg"],
            fg=COLORS["fg"],
            insertbackground=COLORS["fg"],
            font=("Monospace", 9),
            wrap="char",
            state="disabled",
            relief="flat",
        )
        sb = ttk.Scrollbar(body, command=self.text.yview)
        self.text.configure(yscrollcommand=sb.set)
        sb.pack(side="right", fill="y")
        self.text.pack(side="left", fill="both", expand=True)
        for tag in ("error", "warn", "ok", "cmd", "dim"):
            self.text.tag_configure(tag, foreground=COLORS[tag])

    def set_state(self, state, label):
        self.dot.configure(fg=STATE_COLORS[state])
        self.state.configure(text=label)

    def write(self, line, tag=None):
        line = RE_ANSI.sub("", line)
        if tag is None:
            tag = "error" if RE_ERROR.search(line) else "warn" if RE_WARN.search(line) else "ok" if RE_OK.search(line) else None
        at_end = self.text.yview()[1] > 0.999
        self.text.configure(state="normal")
        self.text.insert("end", line if line.endswith("\n") else line + "\n", tag)
        excess = int(self.text.index("end-1c").split(".")[0]) - MAX_LINES
        if excess > 0:
            self.text.delete("1.0", f"{excess + 1}.0")
        self.text.configure(state="disabled")
        if at_end:
            self.text.see("end")

    def clear(self):
        self.text.configure(state="normal")
        self.text.delete("1.0", "end")
        self.text.configure(state="disabled")


class App(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("HEEPokranios")
        self.geometry("1000x700")
        self.minsize(600, 400)

        self.q = queue.Queue()  # (target, payload) from worker threads
        self.busy = False
        self.proc = None  # running make process
        self.ser = None
        self.uart_stop = threading.Event()
        self.ocd_ready = False
        self.ocd_alive = pid_alive(OPENOCD_PID)
        self.closing = False
        self.target = None  # None | 'running' | 'halted'
        # Only show an existing OpenOCD log if that OpenOCD is still running
        try:
            self.ocd_pos = 0 if self.ocd_alive else os.path.getsize(OPENOCD_LOG)
        except OSError:
            self.ocd_pos = 0
        self.uart_port = makefile_default("UART_PORT", "/dev/serial/by-id/usb-FTDI_Quad_RS232-HS-if02-port0")

        # --- controls ---
        bar = ttk.Frame(self, padding=6)
        bar.pack(fill="x")
        self.btn_connect = ttk.Button(bar, text="Connect", command=self.connect)
        self.btn_connect.pack(side="left")
        self.btn_close = ttk.Button(bar, text="Close", command=self.close_jtag)
        self.btn_close.pack(side="left", padx=(4, 12))
        ttk.Label(bar, text="PLL Hz").pack(side="left")
        self.pll = tk.StringVar(value=makefile_default("PLL_FREQ", "1000000"))
        ttk.Entry(bar, textvariable=self.pll, width=9).pack(side="left", padx=(4, 12))
        ttk.Label(bar, text="App").pack(side="left")
        apps = find_apps()
        last = load_state().get("last_app")
        self.app = tk.StringVar(value=last if last in apps else (apps[0] if apps else ""))
        # Folder tree as cascading menus: hover a folder to open it, click an app to select it
        self.app_btn = ttk.Menubutton(bar, textvariable=self.app, width=32)
        self.app_menu = tk.Menu(self.app_btn, tearoff=False)
        self.fill_menu(self.app_menu, app_tree(apps), top=True)
        self.app_btn["menu"] = self.app_menu
        self.app_btn.pack(side="left", padx=4)
        self.btn_run = ttk.Button(bar, text="Build & Run", command=self.run_app)
        self.btn_run.pack(side="left", padx=4)
        self.btn_pause = ttk.Button(bar, text="Pause", width=7, command=self.pause_resume, state="disabled")
        self.btn_pause.pack(side="left")
        self.btn_restart = ttk.Button(bar, text="Restart", width=7, command=self.restart, state="disabled")
        self.btn_restart.pack(side="left", padx=4)
        self.status = tk.Label(bar, text="Ready", fg=STATE_COLORS["off"], anchor="e")
        self.status.pack(side="right", fill="x", expand=True)

        # --- consoles: OpenOCD/make (top, short) + UART (rest) ---
        panes = ttk.PanedWindow(self, orient="vertical")
        panes.pack(fill="both", expand=True, padx=6, pady=(0, 6))
        self.ocd = Console(panes, "OpenOCD / make", height=9)
        self.uart = Console(panes, "UART", height=20)
        panes.add(self.ocd, weight=0)
        panes.add(self.uart, weight=1)
        self.ocd.set_state("busy" if self.ocd_alive else "off", "starting..." if self.ocd_alive else "not running")

        missing = [v for v in ("RISCV_XHEEP", "CONDA_DEFAULT_ENV") if not os.environ.get(v)]
        if missing:
            self.ocd.write(f"WARNING: {', '.join(missing)} not set, builds will fail. Launch via the heepokranios alias (.private/init.sh)", "warn")
        self.protocol("WM_DELETE_WINDOW", self.on_exit)
        self.after(100, self.poll)

    # ------------------------------------------------------------------ helpers
    def fill_menu(self, menu, node, top=False):
        def key(name):
            is_dir = isinstance(node[name], dict)
            return (not (top and name == "hello_from_heepokranios"), not (is_dir and name == "bringup"), not is_dir, name.lower())

        for name in sorted(node, key=key):
            child = node[name]
            if isinstance(child, dict):
                sub = tk.Menu(menu, tearoff=False)
                self.fill_menu(sub, child)
                menu.add_cascade(label=f"{name}/", menu=sub)
            else:
                menu.add_radiobutton(label=name, value=child, variable=self.app)

    def set_status(self, text, state="off"):
        self.status.configure(text=text, fg=STATE_COLORS[state])

    def set_busy(self, busy):
        self.busy = busy
        for b in (self.btn_connect, self.btn_run):
            b.configure(state="disabled" if busy else "normal")

    def make(self, *args):
        """Run `make <args>` in the repo root (worker thread), streaming output to the top console."""
        cmd = ["make", *args]
        self.q.put(("ocd_cmd", "$ " + " ".join(cmd)))
        self.proc = subprocess.Popen(
            cmd,
            cwd=ROOT,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            stdin=subprocess.DEVNULL,
            text=True,
            errors="replace",
            bufsize=1,
            start_new_session=True,
        )
        for line in self.proc.stdout:
            self.q.put(("ocd", line.rstrip("\n")))
        rc = self.proc.wait()
        self.proc = None
        return rc == 0

    def worker(self, fn):
        if self.busy:
            return
        self.set_busy(True)

        def wrap():
            try:
                fn()
            except Exception as e:  # never leave the GUI stuck in busy state
                self.q.put(("status", (f"Error: {e}", "error")))
            finally:
                self.q.put(("idle", None))

        threading.Thread(target=wrap, daemon=True).start()

    def pll_hz(self):
        try:
            return int(float(self.pll.get()))
        except ValueError:
            return 1000000

    # ------------------------------------------------------------------ actions
    def connect(self):
        pll = self.pll_hz()

        def job():
            self.q.put(("status", (f"Setting PLL to {pll} Hz...", "busy")))
            if not self.make("board_freq", f"PLL_FREQ={pll}"):
                self.q.put(("status", ("board_freq failed: is the board plugged in?", "error")))
                return
            if pid_alive(OPENOCD_PID):
                self.q.put(("ocd", "OpenOCD already running, reusing it"))
            else:
                self.ocd_pos, self.ocd_ready, self.closing = 0, False, False
                if not self.make("jtag_open", "GUI_SERIAL=1"):
                    self.q.put(("status", ("jtag_open failed", "error")))
                    return
            self.q.put(("uart_open", pll))
            self.q.put(("status", ("Connected", "ok")))

        self.worker(job)

    def run_app(self):
        app = self.app.get()
        if not app:
            return
        save_state(last_app=app)

        def job():
            self.q.put(("status", (f"Building {app}...", "busy")))
            if not self.make("jtag_build", f"PROJECT={app}"):
                self.q.put(("status", (f"Build of {app} failed", "error")))
                return
            if not pid_alive(OPENOCD_PID):
                self.q.put(("status", ("Built, but OpenOCD is not running: press Connect", "error")))
                return
            self.q.put(("uart_mark", f"──────── run {app} ────────"))
            self.q.put(("status", (f"Loading {app}...", "busy")))
            self.q.put(("target", None))
            if self.make("jtag_run", "GUI_MODE=1"):
                self.q.put(("target", "running"))
                self.q.put(("status", (f"{app} running", "ok")))
            else:
                self.q.put(("status", (f"jtag_run of {app} failed", "error")))

        self.worker(job)

    def ocd_tcl(self, *cmds):
        """Send commands to OpenOCD's Tcl port (worker thread); returns the combined replies."""
        out = []
        with socket.create_connection(("localhost", OCD_TCL_PORT), timeout=10) as sk:
            for cmd in cmds:
                self.q.put(("ocd_cmd", "> " + cmd))
                sk.sendall(cmd.encode() + b"\x1a")
                reply = b""
                while not reply.endswith(b"\x1a"):
                    chunk = sk.recv(4096)
                    if not chunk:
                        raise ConnectionError("OpenOCD closed the Tcl connection")
                    reply += chunk
                text = reply[:-1].decode(errors="replace").strip()
                for line in text.splitlines():
                    self.q.put(("ocd", line))
                out.append(text)
        return out

    def pause_resume(self):
        if self.target == "halted":

            def job():
                self.ocd_tcl("resume")
                self.q.put(("target", "running"))
                self.q.put(("status", ("Resumed", "ok")))

        else:

            def job():
                _, pc = self.ocd_tcl("halt", "reg pc")
                self.q.put(("target", "halted"))
                m = re.search(r"0x[0-9a-fA-F]+", pc)
                self.q.put(("status", (f"Paused at pc {m.group(0) if m else '?'}", "busy")))

        self.worker(job)

    def restart(self):
        def job():
            self.q.put(("uart_mark", "──────── restart ────────"))
            self.ocd_tcl("reset halt", f"reg pc {BOOT_PC}", "resume")
            self.q.put(("target", "running"))
            self.q.put(("status", ("Restarted", "ok")))

        self.worker(job)

    def update_controls(self):
        ok = self.ocd_ready and not self.busy
        self.btn_pause.configure(state="normal" if ok else "disabled", text="Resume" if self.target == "halted" else "Pause")
        self.btn_restart.configure(state="normal" if ok else "disabled")

    def close_jtag(self, wait=False):
        self.target = None
        self.closing = True
        self.ocd_ready = False
        self.uart_close()
        if self.proc:  # stop a running build/run
            try:
                os.killpg(self.proc.pid, signal.SIGTERM)
            except OSError:
                pass
        cmd = ["make", "-s", "jtag_close"]
        if wait:
            subprocess.run(cmd, cwd=ROOT, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=15)
        else:
            self.ocd.write("$ " + " ".join(cmd), "cmd")
            subprocess.Popen(cmd, cwd=ROOT, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            self.ocd.set_state("off", "closed")
            self.set_status("JTAG closed", "off")

    def on_exit(self):
        try:
            self.close_jtag(wait=True)
        finally:
            try:
                os.remove(LOCK_FILE)
            except OSError:
                pass
            self.destroy()

    # ------------------------------------------------------------------ UART
    def uart_open(self, pll):
        if self.ser:
            return
        baud = round(pll / 20)  # see UART_BAUD in the makefile
        if serial is None:
            self.uart.set_state("error", "pyserial not installed")
            return
        if not os.path.exists(self.uart_port):
            self.uart.set_state("error", f"port not found: {self.uart_port}")
            return
        try:
            self.ser = serial.Serial(self.uart_port, baud, timeout=0.1)
        except (serial.SerialException, OSError) as e:
            self.uart.set_state("error", f"cannot open: {e}")
            return
        self.uart.set_state("ok", f"connected @ {baud} baud")
        self.uart_stop.clear()
        threading.Thread(target=self.uart_reader, args=(self.ser,), daemon=True).start()

    def uart_reader(self, ser):
        buf, last = "", time.time()
        try:
            logf = open(UART_LOG, "a")
        except OSError:
            logf = None
        try:
            while not self.uart_stop.is_set():
                data = ser.read(256)
                if data:
                    text = data.decode(errors="replace").replace("\r\n", "\n").replace("\r", "\n")
                    text = RE_CTRL.sub("", text)
                    if logf:
                        logf.write(text)
                        logf.flush()
                    buf += text
                    last = time.time()
                    *lines, buf = buf.split("\n")
                    for ln in lines:
                        self.q.put(("uart", ln))
                elif buf and time.time() - last > 0.3:  # flush a partial line (e.g. a prompt)
                    self.q.put(("uart", buf))
                    buf = ""
        except Exception as e:  # device unplugged etc.
            if not self.uart_stop.is_set():
                self.q.put(("uart_state", ("error", f"lost: {e}")))
        finally:
            if logf:
                logf.close()

    def uart_close(self):
        self.uart_stop.set()
        if self.ser:
            try:
                self.ser.close()
            except Exception:
                pass
            self.ser = None
        self.uart.set_state("off", "disconnected")

    # ------------------------------------------------------------------ polling
    def tail_openocd(self):
        try:
            size = os.path.getsize(OPENOCD_LOG)
        except OSError:
            return
        if size < self.ocd_pos:  # log was recreated by a new OpenOCD
            self.ocd_pos = 0
        if size == self.ocd_pos:
            return
        with open(OPENOCD_LOG, errors="replace") as f:
            f.seek(self.ocd_pos)
            chunk = f.read()
            self.ocd_pos = f.tell()
        for line in chunk.splitlines():
            self.ocd.write(line)
            if "Listening on port 3333" in line:
                self.ocd_ready = True

    def poll(self):
        try:
            while True:
                kind, val = self.q.get_nowait()
                if kind == "ocd":
                    self.ocd.write(val)
                elif kind == "ocd_cmd":
                    self.ocd.write(val, "cmd")
                elif kind == "ocd_state":
                    self.ocd.set_state(*val)
                elif kind == "uart":
                    self.uart.write(val)
                elif kind == "uart_mark":
                    self.uart.write(val, "dim")
                elif kind == "uart_state":
                    self.ser = None
                    self.uart.set_state(*val)
                elif kind == "uart_open":
                    self.uart_open(val)
                elif kind == "status":
                    self.set_status(*val)
                elif kind == "idle":
                    self.set_busy(False)
                elif kind == "target":
                    self.target = val
        except queue.Empty:
            pass

        self.tail_openocd()
        alive = pid_alive(OPENOCD_PID)
        if alive:
            if self.ocd_ready:
                self.ocd.set_state("ok", "connected (gdb port 3333)")
            else:
                self.ocd.set_state("busy", "starting...")
        elif self.ocd_alive and not self.closing:  # OpenOCD exited on its own (e.g. no target found)
            self.ocd_ready = False
            self.ocd.set_state("error", "stopped: see log above")
        if not alive:
            self.target = None
        self.ocd_alive = alive
        self.update_controls()
        self.after(200, self.poll)


if __name__ == "__main__":
    single_instance()
    App().mainloop()
