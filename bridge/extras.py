"""Timers, alarms, reminders and the night light.

Claude asks for these by adding a tag such as [[timer 600 pasta]] to its reply;
the tags are acted on here and never read aloud.
"""
import datetime
import json
import pathlib
import re
import time

HERE = pathlib.Path(__file__).resolve().parent
SAVED = HERE / "reminders.json"
TAG = re.compile(r"\[\[\s*(timer|alarm|cancel|light)\b([^\]]*)\]\]", re.I)

INSTRUCTIONS = (
    "You can set timers, alarms and reminders and control your base lights by "
    "adding a tag at the very end of your reply. The tags are not read aloud, so "
    "also confirm in words.\n"
    "[[timer SECONDS label]] counts down, e.g. [[timer 600 pasta]].\n"
    "[[alarm HH:MM label]] or [[alarm YYYY-MM-DD HH:MM label]] rings at a clock "
    "time in 24-hour form, e.g. [[alarm 15:00 call mum]]. Use it for reminders.\n"
    "[[cancel label]] or [[cancel all]] removes them.\n"
    "[[light RRGGBB]] leaves the base lights on in that colour (use values "
    "such as a07020 for a warm night light, or 402808 if asked for dim); [[light off]] turns them off.\n"
    "Each message starts with the current time and what is pending; rely on that "
    "and do not read it out unless asked."
)


def spoken_span(seconds):
    seconds = int(round(seconds))
    parts = []
    for size, name in ((3600, "hour"), (60, "minute"), (1, "second")):
        count, seconds = divmod(seconds, size)
        if count:
            parts.append(f"{count} {name}{'s' if count > 1 else ''}")
    return " and ".join(parts) or "now"


def visible(rgb):
    """The base lights barely show very dark colours, so brighten those."""
    peak = max(rgb)
    return bytes(c * 64 // peak for c in rgb) if 0 < peak < 64 else rgb


class Reminders:
    def __init__(self, path=SAVED):
        self.path = path
        try:
            self.items = json.loads(path.read_text())
        except (OSError, ValueError):
            self.items = []

    def save(self):
        self.path.write_text(json.dumps(self.items))

    def add(self, kind, due, label):
        self.items.append({"kind": kind, "due": due, "label": label[:80]})
        self.save()

    def cancel(self, label):
        label = label.lower()
        self.items = [] if label in ("", "all") else [
            i for i in self.items if label not in (i["label"] or i["kind"]).lower()]
        self.save()

    def context(self):
        """Prepended to each question, so Claude knows the time and what's set."""
        pending = "; ".join(
            f"{i['kind']} '{i['label']}' due {time.strftime('%a %H:%M', time.localtime(i['due']))}"
            f" (in {spoken_span(i['due'] - time.time())})"
            for i in self.items) or "none"
        return f"[Now: {time.strftime('%A %d %B %Y %H:%M')}. Pending: {pending}]"

    def due(self):
        """Take out whatever is due and return what to say for each."""
        now = time.time()
        ready = [i for i in self.items if i["due"] <= now]
        if not ready:
            return []
        self.items = [i for i in self.items if i["due"] > now]
        self.save()
        lines = []
        for i in ready:
            if i["kind"] == "timer":
                line = f"Time's up! Your {i['label']} timer is done." if i["label"] else "Time's up! Your timer is done."
            else:
                line = f"Reminder: {i['label']}." if i["label"] else "Your alarm is going off!"
            if now - i["due"] > 120:
                line = "I'm late with this one. " + line
            lines.append(line)
        return lines


def parse_alarm(text, now=None):
    """'[YYYY-MM-DD] HH:MM label' -> (timestamp, label); None if unreadable."""
    now = now or datetime.datetime.now()
    m = re.match(r"\s*(?:(\d{4}-\d\d-\d\d)[ T])?(\d{1,2}):(\d\d)\s*(.*)", text)
    if not m:
        return None
    try:
        day = datetime.date.fromisoformat(m[1]) if m[1] else now.date()
        due = datetime.datetime.combine(day, datetime.time(int(m[2]), int(m[3])))
    except ValueError:
        return None
    if due <= now:
        if m[1]:
            return None
        due += datetime.timedelta(days=1)
    return due.timestamp(), m[4].strip()


def act(reply, reminders, set_light, log):
    """Carry out the tags in a finished reply."""
    for kind, rest in TAG.findall(reply):
        kind, rest = kind.lower(), rest.strip()
        done = False
        if kind == "timer":
            m = re.match(r"(\d+)\s*(.*)", rest)
            if m and 0 < int(m[1]) <= 7 * 86400:
                reminders.add("timer", time.time() + int(m[1]), m[2].strip())
                done = True
        elif kind == "alarm":
            parsed = parse_alarm(rest)
            if parsed:
                reminders.add("alarm", *parsed)
                done = True
        elif kind == "cancel":
            reminders.cancel(rest)
            done = True
        elif kind == "light":
            if rest.lower() == "off":
                rest = "000000"
            if re.fullmatch(r"#?[0-9a-fA-F]{6}", rest):
                set_light(visible(bytes.fromhex(rest.lstrip("#"))))
                done = True
        log("did:" if done else "could not do:", kind, rest)


def chime(rate=22050):
    """Three short rising beeps as 16-bit mono PCM."""
    import numpy as np
    t = np.arange(int(rate * 0.12)) / rate
    gap = np.zeros(int(rate * 0.05))
    notes = [np.concatenate([np.sin(2 * np.pi * f * t) * np.hanning(len(t)), gap])
             for f in (880, 1175, 1568)]
    return (np.concatenate(notes) * 9000).astype("<i2").tobytes()
