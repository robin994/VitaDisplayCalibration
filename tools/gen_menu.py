#!/usr/bin/env python3
"""Generate Settings' native list/toggle markup from the supported calibration ranges."""
from pathlib import Path
from copy import deepcopy
import re
import xml.etree.ElementTree as ET
import sys

out = Path(sys.argv[1])
suite = "--suite" in sys.argv[2:]
boot_auto = "--suite-boot-auto" in sys.argv[2:]
boot_trial = "--suite-boot-trial" in sys.argv[2:]
boot_read = "--suite-boot-read" in sys.argv[2:] or boot_trial or boot_auto
manual = "--suite-manual" in sys.argv[2:] or boot_read
release = "--release" in sys.argv[2:] or suite or manual
iftu_levels = "--iftu-levels" in sys.argv[2:] or release
iftu_live = "--iftu-live" in sys.argv[2:] or iftu_levels
iftu_pulse = "--iftu-pulse" in sys.argv[2:]
iftu_probe = "--iftu-probe" in sys.argv[2:] or iftu_pulse
user_persist = "--user-persist" in sys.argv[2:] or iftu_probe or iftu_live
kernel_test = "--kernel-test" in sys.argv[2:] or user_persist
diagnostic = "--diagnostic" in sys.argv[2:] or kernel_test
root = ET.Element(
    "setting_list",
    id="vdc_calibration",
    title=(
        "Calibrazione schermo"
        if release
        else (
            "Calibrazione schermo (test 7)"
            if iftu_levels
            else (
                "Calibrazione schermo (test 6)"
                if iftu_live
                else (
                    "Calibrazione schermo (test 5)"
                    if iftu_pulse
                    else (
                        "Calibrazione schermo (test 4)"
                        if iftu_probe
                        else (
                            "Calibrazione schermo (test 3)"
                            if user_persist
                            else (
                                "Calibrazione schermo (test 2)"
                                if kernel_test
                                else (
                                    "Calibrazione schermo (test)"
                                    if diagnostic
                                    else "Calibrazione schermo"
                                )
                            )
                        )
                    )
                )
            )
        )
    ),
    icon="tex_spanner",
)


def toggle(key, title, description):
    ET.SubElement(
        root,
        "toggle_switch",
        id="vdc_" + key,
        key="/CONFIG/VDC/" + key,
        title=title,
        description=description,
    )


def opts(key, title, values, description=None):
    a = {"id": "vdc_" + key, "key": "/CONFIG/VDC/" + key, "title": title}
    if description:
        a["description"] = description
    node = ET.SubElement(root, "list", a)
    for i, (v, label) in enumerate(values):
        ET.SubElement(node, "list_item", id=f"vdc_{key}_{i}", title=str(label), value=str(v))


def nums(lo, hi, step, suffix=""):
    return [(v, str(v) + suffix) for v in range(lo, hi + 1, step)]


if iftu_live:
    ET.SubElement(
        root,
        "label",
        id="vdc_diagnostic",
        title=(
            "v0.2.1 (alpha)"
            if boot_auto
            else (
                "v0.2.0 (boot stable trial)"
                if boot_trial
                else (
                    "v0.2.0 (boot read test)"
                    if boot_read
                    else (
                        "v0.2.0 (manual test)"
                        if manual
                        else (
                            "v0.2.0 (development)"
                            if suite
                            else (
                                "v0.1.0 (alpha)"
                                if release
                                else (
                                    "Test 7: RGB e livelli avanzati"
                                    if iftu_levels
                                    else "Test 6: calibrazione RGB"
                                )
                            )
                        )
                    )
                )
            )
        ),
        description=(
            "Build sperimentale. Disattiva le modifiche prima della sospensione."
            if suite or manual
            else "Attivazione manuale. Non modificare la correzione Sony o altri plugin display durante il test. Disattiva prima della sospensione."
        ),
    )
    opts(
        "enable",
        "Calibrazione",
        [
            (0, "Disattivata"),
            (1, "Attiva"),
            (2, "Ripristina colori originali"),
            (3, "Riapplica valori"),
        ],
        (
            "Il profilo salvato viene riapplicato dopo l avvio. Disattiva temporaneamente o scegli Originale per i colori di fabbrica."
            if boot_auto
            else (
                "Applica i valori salvati. Avvio automatico opzionale."
                if suite
                else "Applica i valori salvati. Al riavvio resta disattivata."
            )
        ),
    )
    opts(
        "status",
        "Stato hardware",
        list(
            enumerate(
                [
                    "Disattivata",
                    "In attesa",
                    "Applicata al CSC",
                    "Conflitto / non supportato",
                    "Errore hardware",
                    "Errore configurazione",
                ]
            )
        ),
        "Sola lettura. Riapri il menu per aggiornare lo stato.",
    )
    if boot_read:
        opts(
            "boot_read_status",
            "Test lettura al riavvio",
            [
                (0, "In attesa"),
                (1, "Lettura in corso"),
                (2, "Configurazione valida"),
                (3, "Errore configurazione"),
            ],
            "Sola lettura. Riapri il menu per aggiornare lo stato.",
        )
    if boot_auto:
        toggle(
            "quick_menu_visible",
            "Mostra profili nel menu rapido",
            "Mostra o nascondi il selettore dei profili nel menu del tasto PS. La calibrazione resta invariata. La modifica vale dalla prossima apertura del menu rapido.",
        )
        opts(
            "startup_ready",
            "Prontezza avvio",
            list(
                enumerate(
                    [
                        "In attesa",
                        "API non disponibile",
                        "Attesa SceShell",
                        "Attesa display principale",
                        "Attesa display attivo",
                        "Verifica stabilita display",
                        "Sistema e display stabili",
                    ]
                )
            ),
            "Sola lettura. Riapri il menu per aggiornare lo stato.",
        )
        opts(
            "startup_status",
            "Ripristino al riavvio",
            list(
                enumerate(
                    [
                        "In attesa",
                        "Lettura in corso",
                        "Colori originali",
                        "In applicazione",
                        "Applicata",
                        "Bloccata per sicurezza",
                        "Errore configurazione",
                        "Avvio saltato",
                    ]
                )
            ),
            "Ripristino automatico predefinito. In caso di errore il tentativo viene bloccato per sicurezza.",
        )
    if boot_trial:
        opts(
            "trial_ready",
            "Prontezza avvio",
            list(
                enumerate(
                    [
                        "In attesa",
                        "API non disponibile",
                        "Attesa SceShell",
                        "Attesa display principale",
                        "Attesa display attivo",
                        "Verifica stabilita display",
                        "Sistema e display stabili",
                    ]
                )
            ),
            "Sola lettura. Riapri il menu per aggiornare lo stato.",
        )
        opts(
            "trial_arm",
            "Prova al prossimo riavvio",
            [(0, "Disattivata"), (2, "Accetto il rischio e attivo")],
            "ATTENZIONE: possibile blocco della console. Prova prima la calibrazione. Vale per un solo riavvio; le modifiche successive annullano il consenso.",
        )
        opts(
            "trial_status",
            "Stato prova avvio",
            list(
                enumerate(
                    [
                        "In attesa",
                        "Lettura in corso",
                        "Disattivata",
                        "In applicazione",
                        "Applicata",
                        "Consenso consumato / blocco",
                        "Errore configurazione",
                        "Avvio saltato",
                    ]
                )
            ),
            "Sola lettura. Riapri il menu per aggiornare lo stato.",
        )
    if suite:
        opts(
            "auto_boot",
            "Applica al riavvio",
            [(0, "Disattivata"), (2, "Accetto il rischio e attivo")],
            "ATTENZIONE: un errore al riavvio puo rendere lo schermo inutilizzabile. Prova prima la calibrazione. Tieni premuto L all'avvio o rimuovi i plugin via taiHEN per il recupero.",
        )
        opts(
            "boot_status",
            "Stato avvio automatico",
            list(
                enumerate(
                    [
                        "Pronto",
                        "In attesa",
                        "Applicata",
                        "Bloccata per sicurezza",
                        "Errore hardware",
                        "Avvio saltato",
                        "Consenso richiesto",
                    ]
                )
            ),
            "Sola lettura. Riapri il menu per aggiornare lo stato.",
        )
elif iftu_pulse:
    ET.SubElement(
        root,
        "label",
        id="vdc_diagnostic",
        title="Test 5: prova temporanea",
        description="Mantieni lo schermo acceso e resta in questo menu durante la prova.",
    )
    opts(
        "probe_test",
        "Prova bianco e nero",
        [
            (0, "Pronto"),
            (1, "Prova 5 secondi"),
            (2, "Prova e ripristino completati"),
            (3, "Prova non riuscita"),
        ],
        "Attiva la scala di grigi per cinque secondi, poi ripristina. Non sospendere la console.",
    )
elif iftu_probe:
    ET.SubElement(
        root,
        "label",
        id="vdc_diagnostic",
        title="Test 4: lettura hardware",
        description="Nessuna scrittura ai registri. Esegui la lettura solo con lo schermo acceso.",
    )
    opts(
        "probe_test",
        "Diagnostica display",
        [
            (0, "Pronto"),
            (1, "Esegui lettura"),
            (2, "Lettura completata"),
            (3, "Lettura non riuscita"),
        ],
        "Dopo la lettura, esci e rientra in Calibrazione per aggiornare lo stato.",
    )
elif user_persist:
    ET.SubElement(
        root,
        "label",
        id="vdc_diagnostic",
        title="Test 3: salvataggio automatico",
        description="Valori salvati ad ogni modifica. Correzione schermo ancora disattivata.",
    )
elif kernel_test:
    ET.SubElement(
        root,
        "label",
        id="vdc_diagnostic",
        title="Test 2: kernel senza display",
        description="Cambia prima i valori; salva solo dopo aver verificato che il menu funziona.",
    )
elif diagnostic:
    ET.SubElement(
        root,
        "label",
        id="vdc_diagnostic",
        title="Diagnostica: solo RAM",
        description="Nessuna modifica allo schermo. I valori vengono azzerati alla chiusura delle Impostazioni.",
    )
else:
    toggle("enable", "Attiva calibrazione (sperimentale)", "Si disattiva a ogni riavvio.")
    opts(
        "status",
        "Stato (sola lettura)",
        list(
            enumerate(
                [
                    "Disattivata",
                    "In attesa",
                    "Applicata al CSC",
                    "Hardware non supportato",
                    "Errore hardware",
                    "Errore configurazione",
                ]
            )
        ),
        "Lo stato viene aggiornato riaprendo il menu.",
    )
opts(
    "profile",
    "Profilo / ripristino",
    list(
        enumerate(
            [
                "Originale (disattiva e ripristina)",
                "Naturale",
                "Caldo",
                "Freddo",
                "Vivido",
                "Notturno",
                "Personalizzato",
            ]
        )
    ),
)
opts("temp", "Temperatura colore", nums(3000, 10000, 250, " K"))
opts("hue", "Tonalita", nums(-180, 180, 5, " deg"))
opts("sat", "Saturazione", nums(0, 150, 5, "%"))
opts(
    "contrast", "Contrasto (gain)", nums(70, 130, 5, "%"), "Gain RGB: conserva il livello del nero."
)
for k, t in [("red", "Rosso"), ("green", "Verde"), ("blue", "Blu")]:
    opts(k, t + " - bilanciamento bianco", nums(80, 120, 5, "%"))
opts("tint", "Tint verde / magenta", nums(-20, 20, 5))
opts("bluefilter", "Riduzione luce blu", nums(0, 50, 5, "%"))
if not iftu_live or iftu_levels:
    opts(
        "black",
        "Livello nero - limite inferiore",
        nums(0, 20, 1, "%"),
        "Alza il minimo della gamma RGB; puo ridurre il dettaglio nelle ombre.",
    )
    opts(
        "white",
        "Livello bianco - limite superiore",
        nums(80, 100, 1, "%"),
        "Limita le alte luci entro l'intervallo nativo.",
    )
    opts(
        "lift",
        "Sollevamento ombre",
        nums(0, 15, 1, "%"),
        "Offset RGB positivo con compensazione del gain.",
    )
if not diagnostic:
    toggle(
        "invert",
        "Inversione colori",
        "Inverte rispetto all'impostazione di accessibilita originale.",
    )
if not iftu_live:
    opts(
        "gamma_preview",
        "Gamma - solo anteprima",
        [(v, f"{v/100:.2f}") for v in range(50, 201, 5)],
        "Usata nella schermata test, non applicata ai giochi.",
    )
else:
    ET.SubElement(
        root,
        "label",
        id="vdc_note",
        title=(
            "Gamma non disponibile in questa build"
            if iftu_levels
            else "Livelli e gamma non attivi in questa build"
        ),
    )
if user_persist:
    opts(
        "save_test",
        "Stato salvataggio" if release else "Salvataggio diagnostico",
        [(0, "Pronto / non salvato"), (1, "Salva ora"), (2, "Salvato"), (3, "Errore salvataggio")],
        "Salvataggio da Impostazioni; riapri il menu per verificare lo stato.",
    )
elif kernel_test:
    opts(
        "save_test",
        "Salvataggio diagnostico",
        [(0, "Pronto / non salvato"), (1, "Salva ora"), (2, "Salvato"), (3, "Errore salvataggio")],
        "Scrittura su file in un thread separato. Riapri il menu per aggiornare lo stato.",
    )
if not diagnostic:
    opts(
        "visual",
        "Slider e schermate di calibrazione",
        [(0, "Annulla"), (1, "Apri pannello visivo")],
        "Richiede VitaDisplayCalibration.vpk",
    )
    ET.SubElement(
        root, "label", id="vdc_note", title="Gamma di sistema non disponibile in questa build"
    )
if suite or manual:
    ET.SubElement(root, "label", id="vdc_brightness_label", title="Luminosita hardware")
    opts(
        "brightness_mode",
        "Luminosita estesa",
        [(0, "Originale"), (1, "OLED: attenuazione nativa"), (2, "LCD: curva estesa")],
        "Sperimentale. Non usare insieme a VitaBright. Disattiva prima della sospensione.",
    )
    opts(
        "brightness_status",
        "Stato luminosita",
        list(
            enumerate(
                [
                    "Disattivata",
                    "In attesa",
                    "Applicata",
                    "Conflitto / non supportato",
                    "Errore hardware",
                    "Errore configurazione",
                ]
            )
        ),
        "Sola lettura. Riapri il menu per aggiornare lo stato.",
    )
    if manual:
        opts(
            "saved_brightness",
            "Luminosita salvata",
            [
                (0, "Originale"),
                (1, "OLED: attenuazione nativa"),
                (2, "LCD: curva estesa"),
                (3, "Riapplica valori"),
            ],
            "Preferenza salvata. Seleziona Riapplica valori per provarla; nessuna modifica automatica al riavvio.",
        )
if suite:
    ET.SubElement(root, "label", id="vdc_night_label", title="Night Shift")
    opts(
        "night_mode",
        "Modalita automatica",
        [(0, "Disattivata"), (1, "Orari manuali"), (2, "Alba e tramonto")],
        "Attiva la calibrazione per usare Night Shift. La temperatura manuale resta salvata.",
    )
    opts("day_temp", "Temperatura diurna", nums(3000, 10000, 250, " K"))
    opts("night_temp", "Temperatura notturna", nums(3000, 10000, 250, " K"))
    times = [(v, f"{v//60:02d}:{v%60:02d}") for v in range(0, 1440, 15)]
    opts("sunrise", "Inizio giorno", times)
    opts("sunset", "Inizio notte", times)
    opts("transition", "Durata transizione", nums(15, 120, 15, " min"))
    opts("latitude", "Latitudine (nord +)", nums(-85, 85, 5, " deg"))
    opts("longitude", "Longitudine (est +)", nums(-180, 180, 5, " deg"))
    opts(
        "effective_temp",
        "Temperatura effettiva (circa)",
        nums(3000, 10000, 250, " K"),
        "Sola lettura. Riapri il menu per aggiornare lo stato.",
    )

LOCALES = ("it", "en", "fr", "es", "de", "pt")
catalog = {}
for line in (
    Path(__file__).with_name("menu_translations.tsv").read_text(encoding="utf-8").splitlines()
):
    if not line or line.startswith("#"):
        continue
    cells = line.split("\t")
    if len(cells) != len(LOCALES) or not all(cells) or cells[0] in catalog:
        raise ValueError(f"Invalid translation row: {line}")
    catalog[cells[0]] = dict(zip(LOCALES, cells))


def fragment(locale):
    tree = deepcopy(root)
    for node in tree.iter():
        for attr in ("title", "description"):
            if attr not in node.attrib:
                continue
            value = node.attrib[attr]
            # Numeric choices are language-independent; their IDs, registry
            # keys, and numeric values never change during localization.
            if value in (
                "v0.1.0 (alpha)",
                "v0.2.0 (development)",
                "v0.2.0 (manual test)",
                "v0.2.0 (boot read test)",
                "v0.2.0 (boot trial)",
                "v0.2.0 (boot stable trial)",
                "v0.2.1 (alpha)",
            ) or re.fullmatch(r"(?:-?\d+(?:\.\d+)?(?: K|%| deg| min)?|\d{2}:\d{2})", value):
                continue
            if value not in catalog:
                raise ValueError(f"Missing translation: {value}")
            node.attrib[attr] = catalog[value][locale]
    ET.indent(tree, space="  ")
    return "\n" + ET.tostring(tree, encoding="unicode") + "\n"


def c_literal(text):
    # Explicit byte escapes preserve UTF-8 regardless of compiler charset.
    return (
        '"'
        + "".join(
            chr(b) if 32 <= b <= 126 and b not in (34, 92) else f"\\{b:03o}"
            for b in text.encode("utf-8")
        )
        + '"'
    )


locale = next((x.split("=", 1)[1] for x in sys.argv[2:] if x.startswith("--locale=")), "en")
if locale not in LOCALES:
    locale = "en"
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text(fragment(locale), encoding="utf-8")
source = next((x.split("=", 1)[1] for x in sys.argv[2:] if x.startswith("--c-source=")), None)
if source:
    code = ['#include "menu_locale.h"', "#include <psp2/system_param.h>"]
    for lang in LOCALES:
        code.append(f"static const char menu_{lang}[] =")
        code.extend(c_literal(line) for line in fragment(lang).splitlines(keepends=True))
        code.append(";")
    code.extend(
        ["const char *vdc_menu_fragment(int language,size_t *size) {", "    switch(language) {"]
    )
    for lang, names in (
        ("it", ("ITALIAN",)),
        ("fr", ("FRENCH",)),
        ("es", ("SPANISH",)),
        ("de", ("GERMAN",)),
        ("pt", ("PORTUGUESE_PT", "PORTUGUESE_BR")),
    ):
        code.extend("    case SCE_SYSTEM_PARAM_LANG_" + name + ":" for name in names)
        code.append(f"        *size=sizeof(menu_{lang})-1; return menu_{lang};")
    code.extend(["    default: *size=sizeof(menu_en)-1; return menu_en;", "    }", "}"])
    Path(source).write_text("\n".join(code) + "\n", encoding="ascii")
