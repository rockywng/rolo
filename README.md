# Rolo

A voice assistant for the M5Stack StackChan (CoreS3).

- `starter/` – robot firmware (PlatformIO): face, head movement, touch and motion
  reactions, lights, sleep, and updates over Wi-Fi.
- `bridge/` – PC program: hears "Rolo", transcribes locally, asks Claude through
  the Claude Code CLI and speaks the reply. Also handles timers and reminders.
- `windows/Rolo.cmd` – starts the bridge at Windows sign-in (through WSL). Put it
  in the Startup folder.

## Setup

1. `cp starter/include/secrets.h.example starter/include/secrets.h` and set a password.
2. Install PlatformIO. Flash the robot over USB the first time
   (`pio run -t upload` in `starter/`), then join the `StackChan-Setup` Wi-Fi to
   give it your network. Later updates: `./update.sh <robot-ip>`.
   Back up the factory firmware before the first flash.
3. In `bridge/`: `python3 -m venv .venv && .venv/bin/pip install -r requirements.txt`.
4. Download the Piper voice `en_US-ryan-medium` (`.onnx` and `.onnx.json`) into
   `bridge/voices/`.
5. Install Claude Code, sign in, and run `./run.sh`.

Put your home city in `bridge/city.txt` for weather. `update.sh` expects
PlatformIO at `~/stackchan/.venv`, and the project at `~/stackchan`.

## Credits

Hardware details follow M5Stack's StackChan firmware. The speech in
`starter/src/clips.h` was generated with the Piper `en_US-ryan-medium` voice;
see that voice's model card for its terms before reusing the audio.
