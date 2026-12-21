"""Stops the shell commands that would switch the Vita off or make the emulator audible (reads the hook's JSON on stdin).

Exit 2 blocks the command and shows the message to the agent; 0 lets it through. It sees only the command's text.
"""
import json
import os
import re
import shlex
import sys

SENDS = r"\b(nc|ncat|netcat|socat|telnet)\b|/dev/tcp/|\bsocket\b|create_connection"
LAUNCHERS = {"open", "nohup", "exec", "time", "env", "caffeinate"}


def runs_vita3k(cmd):
    """The emulator's program as the command itself, not as an argument (ls, grep) or part of a path."""
    for part in re.split(r"[;&|(\n]", cmd):
        try:
            words = shlex.split(part)
        except ValueError:  # a quote that ends in another part
            words = part.split()
        launched = False
        for w in words:
            if os.path.basename(w.rstrip("/)")) in ("Vita3K", "Vita3K.app"):
                return True
            launched = launched or w in LAUNCHERS
            if not (w in LAUNCHERS or re.match(r"\w+=", w) or (launched and w.startswith("-"))):
                break
    return False


def problem(cmd):
    if re.search(SENDS, cmd) and "1338" in cmd and re.search(r"\b(destroy|reboot)\b", cmd):
        return ("vitacompanion's destroy and reboot can leave the Vita switched off, and nobody can switch it on remotely. "
                "Use scripts/vita_usb.py quit to close the game.")
    if any(v.strip("0.") for v in re.findall(r"--audio-volume[ =]+[\"']?([\d.]+)", cmd)):
        return "Test runs stay silent, people take calls next to them: use --audio-volume 0."
    if runs_vita3k(cmd):
        return "Start Vita3K with scripts/vita3k_run.sh: it mutes the emulator and waits for other runs."
    return None


if __name__ == "__main__":
    why = problem(json.load(sys.stdin).get("tool_input", {}).get("command", ""))
    if why:
        print(why, file=sys.stderr)
        sys.exit(2)
