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
    "--suite",
    "--suite-manual",
    "--suite-boot-read",
    "--suite-boot-trial",
    "--suite-boot-auto",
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
            if mode == "--suite":
                nodes = list(tree)
                auto = next(n for n in nodes if n.get("key") == "/CONFIG/VDC/auto_boot")
                assert [n.get("value") for n in auto] == ["0", "2"]
                assert nodes.index(auto) < next(
                    i for i, n in enumerate(nodes) if n.get("key") == "/CONFIG/VDC/profile"
                )
                assert auto.get("description")
            if mode in (
                "--suite-manual",
                "--suite-boot-read",
                "--suite-boot-trial",
                "--suite-boot-auto",
            ):
                keys = {n.get("key") for n in tree.iter() if n.get("key")}
                assert {
                    "/CONFIG/VDC/brightness_mode",
                    "/CONFIG/VDC/brightness_status",
                    "/CONFIG/VDC/saved_brightness",
                } <= keys
                assert ("/CONFIG/VDC/boot_read_status" in keys) == (mode != "--suite-manual")
                assert ("/CONFIG/VDC/trial_arm" in keys) == (mode == "--suite-boot-trial")
                assert ("/CONFIG/VDC/trial_ready" in keys) == (mode == "--suite-boot-trial")
                assert ("/CONFIG/VDC/startup_ready" in keys) == (mode == "--suite-boot-auto")
                assert ("/CONFIG/VDC/startup_status" in keys) == (mode == "--suite-boot-auto")
                assert ("/CONFIG/VDC/quick_menu_visible" in keys) == (mode == "--suite-boot-auto")
                if mode == "--suite-boot-auto":
                    toggle = next(
                        n for n in tree.iter() if n.get("key") == "/CONFIG/VDC/quick_menu_visible"
                    )
                    assert toggle.tag == "toggle_switch" and toggle.get("description")
                assert not keys & {
                    "/CONFIG/VDC/auto_boot",
                    "/CONFIG/VDC/boot_status",
                    "/CONFIG/VDC/night_mode",
                    "/CONFIG/VDC/day_temp",
                    "/CONFIG/VDC/night_temp",
                    "/CONFIG/VDC/effective_temp",
                }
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
    "PASS: 14 menu variants, 6 complete translations, identical IDs/keys/values, English fallback, UTF-8 XML"
)
