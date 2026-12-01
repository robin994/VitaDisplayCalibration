#!/usr/bin/env python3
"""Every locale must have the same menu structure, registry keys and values."""
import subprocess
import sys
import tempfile
from pathlib import Path
import xml.etree.ElementTree as ET

base = Path(__file__).resolve().parents[1]
gen = base / "tools/gen_menu.py"
locales = ("en", "it", "fr", "es", "de", "pt")
modes = (
    "",
    "--diagnostic",
    "--kernel-test",
    "--user-persist",
    "--iftu-probe",
    "--iftu-pulse",
    "--iftu-live",
    "--iftu-levels",
    "--release",
)


def signature(tree):
    return [
        (
            n.tag,
            tuple(sorted((k, v) for k, v in n.attrib.items() if k not in ("title", "description"))),
        )
        for n in tree.iter()
    ]


with tempfile.TemporaryDirectory() as d:
    path = Path(d) / "menu.xml"
    for mode in modes:
        fragments = {}
        for loc in locales + ("unsupported",):
            subprocess.run(
                [sys.executable, str(gen), str(path), f"--locale={loc}"] + ([mode] if mode else []),
                check=True,
            )
            fragments[loc] = path.read_bytes()
            tree = ET.fromstring(fragments[loc])
            assert len(fragments[loc]) + 2711 < 96 * 1024
            assert signature(tree) == signature(ET.fromstring(fragments["en"]))
            ids = [n.get("id") for n in tree.iter() if n.get("id")]
            assert len(ids) == len(set(ids))
            assert all(
                v.strip()
                for n in tree.iter()
                for k, v in n.attrib.items()
                if k in ("title", "description")
            )
        assert fragments["unsupported"] == fragments["en"]
        assert len(set(fragments[loc] for loc in locales)) == len(locales)
        assert ET.fromstring(fragments["en"]).get("title").startswith("Display calibration")
        assert ET.fromstring(fragments["it"]).get("title").startswith("Calibrazione schermo")
print(
    "PASS: 9 menu variants, 6 complete translations, identical IDs/keys/values, English fallback, UTF-8 XML"
)
