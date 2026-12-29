# Makes test/radio.f32 for test_plugin: 20 seconds of a plain beat, 48 kHz, mono, 32-bit float.
import array, math, os

RATE = 48000
out = array.array("f")
for i in range(20 * RATE):
    t = i / RATE
    beat = t % 0.5
    kick = math.sin(2 * math.pi * 55 * beat) * math.exp(-9 * beat)
    bass = 0.35 * math.sin(2 * math.pi * 70 * t)
    high = 0.1 * math.sin(2 * math.pi * 2500 * t)
    out.append(0.5 * (kick + bass + high))
with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "test", "radio.f32"), "wb") as f:
    out.tofile(f)
