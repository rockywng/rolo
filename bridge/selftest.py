"""Checks the pieces without anyone speaking. Usage: selftest.py <ip>"""
import socket, struct, sys, time, re
import numpy as np
import bridge

speech = bridge.Speech()

# 1. Recognition: synthesise a question and run it through the same path.
pcm = np.frombuffer(speech.say("Hey Rolo, what is two plus two?"), "<i2").astype(np.float32) / 32768
pcm = np.interp(np.arange(0, len(pcm), 22050 / 16000), np.arange(len(pcm)), pcm).astype(np.float32)
audio = np.concatenate([np.zeros(16000, np.float32), pcm, np.zeros(24000, np.float32)])
ears = bridge.Ears()
for i in range(0, len(audio) - 511, 512):
    utterance = ears.feed(audio[i:i + 512])
    if utterance is not None:
        t = time.time(); text, _ = speech.transcribe(utterance)
        print(f"heard: {text!r} name matched: {bool(bridge.NAME.search(text))} in {time.time()-t:.1f}s")

# 2. Robot: microphone level, then play a greeting.
password = re.search(r'OTA_PASSWORD "(.*)"', bridge.SECRETS.read_text()).group(1)
with socket.create_connection((sys.argv[1], bridge.PORT), timeout=10) as s:
    s.sendall(f"AUTH {password}\n".encode())
    got, start = b"", time.time()
    while time.time() - start < 3:
        got += s.recv(4096)
    x = np.frombuffer(got[: len(got) // 2 * 2], "<i2").astype(float)
    print(f"mic: {len(x)/(time.time()-start):.0f} samples/s, rms {x.std():.0f}, peak {np.abs(x).max():.0f}")
    greeting = speech.say("Hi, I'm Rolo.")
    bridge.send(s, b"S", greeting)
    bridge.drain(s)
    t = time.time(); s.settimeout(15); s.recv(4096)
    print(f"mic resumed {time.time()-t:.1f}s after a {len(greeting)/44100:.1f}s greeting")
