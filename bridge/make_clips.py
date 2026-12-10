"""Record Rolo's remarks into the firmware. Edit the lines, then run this and
update the robot."""
import pathlib

from piper import PiperVoice

import bridge

LINES = {
    "lift": ["Whoa! Up we go!", "Hey, I can see my house from here!", "Careful, I'm precious cargo!"],
    "shake": ["Whoa, whoa! I'm getting dizzy!", "Easy! My bolts are rattling!", "Okay, okay, I give up!"],
    "knock": ["Who's there?", "Did you hear that?", "Hello? Somebody knocking?"],
}

speech = bridge.Speech.__new__(bridge.Speech)  # the voice only, no recognition
speech.voice = PiperVoice.load(str(bridge.HERE / "voices" / "en_US-ryan-medium.onnx"))
out = ["// Made by bridge/make_clips.py: 16-bit 22050 Hz speech kept in flash.",
       "#pragma once", "#include <Arduino.h>", "", "namespace clips {", "",
       "struct Clip {", "  const int16_t* samples;", "  size_t count;", "};", ""]
for name, lines in LINES.items():
    for i, line in enumerate(lines):
        pcm = memoryview(speech.say(line)).cast("h")
        out.append(f"static const int16_t {name}_{i}[] = {{  // {line}")
        out += [",".join(map(str, pcm[j:j + 24])) + "," for j in range(0, len(pcm), 24)]
        out.append("};")
    items = ", ".join(f"{{{name}_{i}, sizeof({name}_{i}) / 2}}" for i in range(len(lines)))
    out.append(f"static const Clip {name.upper()}[] = {{{items}}};\n")
out.append("}  // namespace clips")
path = pathlib.Path(bridge.HERE.parent / "starter" / "src" / "clips.h")
path.write_text("\n".join(out) + "\n")
print(path, path.stat().st_size // 1024, "KB of source")
