"""Verify the rendered Arena HP bar against the replayed damage states."""
from pathlib import Path
from PIL import Image

proof = Path(__file__).resolve().parent
green = (136, 236, 157)
amber = (255, 167, 81)
label = (235, 248, 239)

def capture(run, number):
    return Image.open(proof / run / "frames" / f"frame-{number:06}.ppm")

def bar_pixels(image, color):
    pixels = image.load()
    points = [(x, y) for y in range(image.height * 4 // 5, image.height)
              for x in range(image.width * 3 // 5, image.width) if pixels[x, y] == color]
    assert points, color
    return min(x for x, _ in points), max(x for x, _ in points), min(y for _, y in points)

def verify_layout(image, color):
    left, right, top = bar_pixels(image, color)
    label_left, _, label_top = bar_pixels(image, label)
    assert left <= right < label_left and abs(label_top - top) <= 2
    x = left + 8
    mp = [y for y in range(top - image.height // 20, top)
          if (p := image.getpixel((x, y)))[2] > 150 and p[2] > p[1] + 60 and p[2] > p[0] + 100]
    assert mp and max(mp) < top
    return right - left + 1

riku = capture("hp-riku-final", 800)
kairi = capture("hp-kairi-final", 790)
damaged = capture("hp-riku-final", 850)
critical = capture("hp-riku-final", 880)

full = verify_layout(riku, green)
assert verify_layout(kairi, green) == full
assert abs(verify_layout(damaged, green) - full * 9 / 20) < 1
assert abs(verify_layout(critical, amber) - full / 20) < 1
log = (proof / "hp-riku-final/run.log").read_text()
assert "remaining=9" in log and "remaining=1" in log
riku.save(proof / "riku-hp-under-mp.png")
kairi.save(proof / "kairi-hp-under-mp.png")
critical.save(proof / "riku-critical-hp.png")
print("Arena HUD pixels match full, 9/20 and 1/20 HP. The MP bar is above HP.")
tall = capture("hp-kairi-tall", 795)
assert tall.size == (800, 1000)
verify_layout(tall, green)
tall.save(proof / "kairi-hp-under-mp-portrait.png")
print("Arena HUD also aligns with MP on the 800×1000 portrait screen.")
result_log = (proof / "hp-riku-result/run.log").read_text()
assert "finished result=3 hp=1,20" in result_log and "all 34 steps done" in result_log
assert verify_layout(capture("hp-riku-result", 950), amber) == verify_layout(critical, amber)
print("The displayed 1 HP holds on the round results screen.")
