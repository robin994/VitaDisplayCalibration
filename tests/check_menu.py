from pathlib import Path
import xml.etree.ElementTree as ET
import sys

root = ET.parse(sys.argv[1]).getroot()
assert root.tag == "setting_list" and root.attrib["id"] == "vdc_calibration"
ids = [n.attrib["id"] for n in root.iter() if "id" in n.attrib]
assert len(ids) == len(set(ids))
keys = {n.attrib["key"].split("/")[-1]: n for n in root if "key" in n.attrib}
assert set(keys) == {
    "enable",
    "status",
    "profile",
    "temp",
    "hue",
    "sat",
    "contrast",
    "red",
    "green",
    "blue",
    "tint",
    "bluefilter",
    "black",
    "white",
    "lift",
    "gamma_preview",
    "visual",
    "invert",
}
expected = {
    "temp": (3000, 10000, 250),
    "hue": (-180, 180, 5),
    "sat": (0, 150, 5),
    "contrast": (70, 130, 5),
    "red": (80, 120, 5),
    "green": (80, 120, 5),
    "blue": (80, 120, 5),
    "tint": (-20, 20, 5),
    "bluefilter": (0, 50, 5),
    "profile": (0, 6, 1),
    "status": (0, 5, 1),
}
expected.update(
    {
        "black": (0, 20, 1),
        "white": (80, 100, 1),
        "lift": (0, 15, 1),
        "gamma_preview": (50, 200, 5),
        "visual": (0, 1, 1),
    }
)
for k, (lo, hi, step) in expected.items():
    values = [int(n.attrib["value"]) for n in keys[k]]
    assert values == list(range(lo, hi + 1, step)), k
print(f"PASS: native menu XML, {len(keys)} controls, {len(ids)} unique IDs")
