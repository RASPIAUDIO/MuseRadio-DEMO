"""Verify the published curves, presets and browser data. Run with Python 3 and numpy."""
import csv
import json
from pathlib import Path
import numpy as np

root = Path(__file__).resolve().parent
names = ["Bypass", "Balanced", "Warm", "Speech"]
runs = list(csv.DictReader((root / "runs.csv").read_text().splitlines()))
table = np.loadtxt(root / "response.csv", delimiter=",", skiprows=1)
grid = 1000 * 2 ** (np.arange(-59, 97) / 24)
np.testing.assert_allclose(table[:, 0], grid, atol=.0001)
settings = json.loads((root / "presets.json").read_text())
viewer = (root / "compare.html").read_text(encoding="utf-8")
view = json.loads(viewer.split("const data=")[1].split(";")[0])
assert view["bands"] == settings["profiles_db"]
np.testing.assert_allclose(view["hz"], grid, atol=.001)
firmware = root.parent.parent / "targets/muse-radio/RadioV01/MuseSystemPage.h"
if firmware.exists() and "const deskProfiles=" in firmware.read_text(encoding="utf-8"):
    profiles = firmware.read_text(encoding="utf-8").split("const deskProfiles=")[1].split(";")[0]
    assert json.loads(profiles) == view["bands"]
conditions = list(csv.DictReader((root / "conditions.csv").read_text().splitlines()))
assert sum(int(row["accepted_cycles"]) for row in conditions if row["mode"] in names) == 154
assert all(int(row["capture_overflows"]) == 0 for row in conditions)
scores = {}
for k, name in enumerate(names):
    trials = []
    for condition in (v for v in conditions if v["mode"] == name):
        selected = [r for r in runs if r["mode"] == name and r["pass"] == condition["pass"]]
        assert selected and all(r["cycles"] == condition["accepted_cycles"] for r in selected)
        f = np.array([float(r["frequency_hz"]) for r in selected])
        assert f[0] == 180 and f[-1] == 16000 and np.all(np.diff(f) > 0)
        trials.append([float(r["relative_db"]) for r in selected])
    assert len(trials) == (3 if k == 0 else 2)
    median = np.median(trials, axis=0)
    weights = np.exp(-.5 * (np.log2(f[None, :] / grid[:, None]) * (3 * 2.355)) ** 2)
    y = (weights @ median) / weights.sum(axis=1)
    np.testing.assert_allclose(table[:, k + 1], y, atol=.00015)
    np.testing.assert_allclose(view["curves"][name], y, atol=.0006)
    np.testing.assert_allclose(np.loadtxt(root / ("rew-" + name.lower() + ".txt"), comments="*"),
                               table[:, [0, k + 1]], atol=.0001)
    middle = (grid >= 250) & (grid <= 4000)
    assert abs(y[middle].mean() - view["levels"][name]) < .001
    idx = (grid >= 250) & (grid <= 10000)
    scores[name] = np.std(y[idx] + np.log2(grid[idx] / 1000))
    print(name, "midrange change %.2f dB, median spread %.2f dB" %
          (y[middle].mean(), np.median(np.ptp(trials, axis=0))))
assert round(scores["Bypass"], 2) == 2.78 and round(scores["Balanced"], 2) == 1.73
print("PASS observed response, target fit, interactive chart, EQ settings and REW text files")
