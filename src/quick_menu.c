/* Optional QuickMenuReborn V2.5 frontend. No startup worker, display writes,
 * storage I/O or kernel call at module_start. Only user-selected presets. */
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/clib.h>
#include <psp2/registrymgr.h>
#include <psp2/system_param.h>
#include <quickmenureborn/qm_reborn.h>
#include "quick_profile.h"
#include "quick_menu_visibility.h"

#define SEPARATOR "vdc_qm_separator"
/* Native separator style used by QuickMenuReborn V2.5. */
#define SEPARATOR_STYLE 0x26C7781E
#define ROW "vdc_qm_row"
#define PREVIOUS "vdc_qm_prev"
#define LABEL "vdc_qm_label"
#define NEXT "vdc_qm_next"
static const char *const widgets[] = {ROW, PREVIOUS, LABEL, NEXT};
#define WIDGET_COUNT 4
#define ALL_WIDGETS ((1u << WIDGET_COUNT) - 1u)

typedef struct {
    const char *title, *profiles[7], *unavailable, *pending, *error, *save_error, *busy;
} Locale;

static const Locale locales[] = {
    {"Display profiles",
     {"Original", "Natural", "Warm", "Cool", "Vivid", "Night", "Custom"},
     "Unavailable",
     "Applying",
     "Unable to apply",
     "Not saved",
     "Try again"},
    {"Profili schermo",
     {"Originale", "Naturale", "Caldo", "Freddo", "Vivido", "Notte", "Personalizzato"},
     "Non disponibile",
     "Applicazione",
     "Errore applicazione",
     "Non salvato",
     "Riprova"},
    {"Profils ecran",
     {"Original", "Naturel", "Chaud", "Froid", "Vif", "Nuit", "Personnalise"},
     "Indisponible",
     "Application",
     "Echec",
     "Non sauvegarde",
     "Reessayer"},
    {"Perfiles pantalla",
     {"Original", "Natural", "Calido", "Frio", "Vivo", "Noche", "Personalizado"},
     "No disponible",
     "Aplicando",
     "Error",
     "No guardado",
     "Reintentar"},
    {"Bildschirmprofile",
     {"Original", "Natuerlich", "Warm", "Kalt", "Lebhaft", "Nacht", "Benutzerdefiniert"},
     "Nicht verfuegbar",
     "Anwenden",
     "Fehler",
     "Nicht gespeichert",
     "Erneut versuchen"},
    {"Perfis de ecra",
     {"Original", "Natural", "Quente", "Frio", "Vivo", "Noite", "Personalizado"},
     "Indisponivel",
     "A aplicar",
     "Erro",
     "Nao guardado",
     "Tenta de novo"},
};
static const Locale *lang = &locales[0];
static int created, separator_created, separator_loaded, visible, requested = -1;
static unsigned loaded;

/* The row is hidden by default. Change only instantiated widgets so OnLoad
 * cannot dereference a child that the framework has yet to create. */
static void layout(void) {
    if (loaded & 1u) {
        QuickMenuRebornSetWidgetSize(ROW, visible ? SCE_PLANE_WIDTH : 0, visible ? 76 : 0, 0, 0);
        QuickMenuRebornSetWidgetColor(ROW, 1, 1, 1, 0);
    }
    for (int i = 1; i < WIDGET_COUNT; i++) {
        if (!(loaded & (1u << i)))
            continue;
        QuickMenuRebornSetWidgetSize(widgets[i], visible ? (i == 2 ? 520 : 128) : 0,
                                     visible ? 64 : 0, 0, 0);
        QuickMenuRebornSetWidgetPosition(widgets[i], visible ? (i - 2) * 340.0f : 0, 0, 0, 0);
        QuickMenuRebornSetWidgetColor(widgets[i], 1, 1, 1, visible ? 1 : 0);
    }
}

static int profile_valid(int p) {
    return p >= VDC_ORIGINAL && p <= VDC_CUSTOM;
}

static void show_profile(int profile, const char *detail) {
    if (!(loaded & (1u << 2)) || !visible)
        return;
    char label[192];
    if (!profile_valid(profile)) {
        sceClibSnprintf(label, sizeof(label), "%s - %s", lang->title, lang->unavailable);
    } else if (detail) {
        sceClibSnprintf(label, sizeof(label), "%s (%s)", lang->profiles[profile], detail);
    } else {
        sceClibSnprintf(label, sizeof(label), "%s: %s", lang->title, lang->profiles[profile]);
    }
    QuickMenuRebornSetWidgetLabel(LABEL, label);
}

static void refresh_title(void) {
    if (!(loaded & (1u << 2)) || !visible)
        return;
    int profile = vdcGet(VDC_QUICK_PROFILE) - VDC_VALUE_BIAS;
    int status = vdcGet(VDC_QUICK_STATUS) - VDC_VALUE_BIAS;
    if (status == VDC_QUICK_PENDING && profile_valid(requested)) {
        show_profile(requested, lang->pending);
        return;
    }
    requested = -1;
    const char *detail = status == VDC_QUICK_PENDING      ? lang->pending
                         : status == VDC_QUICK_ERROR      ? lang->error
                         : status == VDC_QUICK_SAVE_ERROR ? lang->save_error
                                                          : 0;
    show_profile(profile, detail);
}

static ONLOAD_HANDLER(on_separator_load) {
    (void)id;
    separator_loaded = 1;
    visible = vdc_qm_visible() == 1;
    QuickMenuRebornSetWidgetSize(SEPARATOR, visible ? SCE_PLANE_WIDTH : 0,
                                 visible ? SCE_SEPARATOR_HEIGHT : 0, 0, 0);
    QuickMenuRebornSetWidgetColor(SEPARATOR, 1, 1, 1, visible ? 1 : 0);
}

static ONLOAD_HANDLER(on_row_load) {
    (void)id;
    loaded = 1u;
    requested = -1;
    if (!separator_loaded)
        visible = vdc_qm_visible() == 1;
    layout();
}

static ONLOAD_HANDLER(on_child_load) {
    for (int i = 1; i < WIDGET_COUNT; i++) {
        if (!sceClibStrcmp(id, widgets[i])) {
            loaded |= 1u << i;
            break;
        }
    }
    layout();
    refresh_title();
}

static ONLOAD_HANDLER(on_menu_delete) {
    (void)id;
    loaded = 0;
    separator_loaded = 0;
    requested = -1;
    visible = 0;
}

static BUTTON_HANDLER(on_step) {
    (void)id;
    (void)hash;
    if (eventId != QMR_BUTTON_RELEASE_ID || !visible || loaded != ALL_WIDGETS)
        return;
    int direction = (int)(intptr_t)userDat;
    if (direction != -1 && direction != 1)
        return;
    int status = vdcGet(VDC_QUICK_STATUS) - VDC_VALUE_BIAS;
    int profile = vdcGet(VDC_QUICK_PROFILE) - VDC_VALUE_BIAS;
    /* The existing worker serializes apply + save. Do not send more requests
     * while one is outstanding or advance from an unconfirmed selection. */
    if (status == VDC_QUICK_PENDING || !profile_valid(profile)) {
        refresh_title();
        return;
    }
    int next = profile + direction;
    if (next > VDC_CUSTOM)
        next = VDC_ORIGINAL;
    if (next < VDC_ORIGINAL)
        next = VDC_CUSTOM;
    if (next == VDC_CUSTOM && vdcGet(VDC_QUICK_CUSTOM_AVAILABLE) != VDC_VALUE_BIAS + 1)
        next = direction > 0 ? VDC_ORIGINAL : VDC_NIGHT;
    int rc = vdcSet(VDC_QUICK_SELECT, next);
    if (rc == 0) {
        requested = next;
        show_profile(next, lang->pending);
    } else {
        requested = -1;
        show_profile(profile, lang->busy);
    }
}

static void remove_widgets(void) {
    on_menu_delete(0);
    while (created)
        QuickMenuRebornUnregisterWidget(widgets[--created]);
    if (separator_created) {
        QuickMenuRebornUnregisterWidget(SEPARATOR);
        separator_created = 0;
    }
}

int module_start(SceSize args, const void *argp);
#ifndef VDC_QM_HOST_TEST
int _start(SceSize args, const void *argp) __attribute__((weak, alias("module_start")));
#endif

int module_start(SceSize args, const void *argp) {
    (void)args;
    (void)argp;
    int language;
    if (sceRegMgrGetKeyInt("/CONFIG/SYSTEM", "language", &language) >= 0) {
        switch (language) {
        case SCE_SYSTEM_PARAM_LANG_ITALIAN:
            lang = &locales[1];
            break;
        case SCE_SYSTEM_PARAM_LANG_FRENCH:
            lang = &locales[2];
            break;
        case SCE_SYSTEM_PARAM_LANG_SPANISH:
            lang = &locales[3];
            break;
        case SCE_SYSTEM_PARAM_LANG_GERMAN:
            lang = &locales[4];
            break;
        case SCE_SYSTEM_PARAM_LANG_PORTUGUESE_PT:
        case SCE_SYSTEM_PARAM_LANG_PORTUGUESE_BR:
            lang = &locales[5];
            break;
        default:
            break;
        }
    }
    /* Use QMR's native separator style, registered first so it is above
     * the profile row. Its size/opacity follow the same persisted preference. */
    if (!QuickMenuRebornRegisterWidgetFromStyleHash(SEPARATOR, 0, "plane", SEPARATOR_STYLE))
        goto fail;
    separator_created = 1;
    QuickMenuRebornSetWidgetSize(SEPARATOR, 0, 0, 0, 0);
    QuickMenuRebornSetWidgetColor(SEPARATOR, 1, 1, 1, 0);
    QuickMenuRebornAssignOnLoadHandler(on_separator_load, SEPARATOR);
    QuickMenuRebornAssignOnDeleteHandler(on_menu_delete, SEPARATOR);
    /* No new thread or storage read at startup. The row loads on demand. */
    for (int i = 0; i < WIDGET_COUNT; i++) {
        const char *id = widgets[i];
        if (!QuickMenuRebornRegisterWidget(id, i == 0 ? 0 : ROW,
                                           i == 0   ? plane
                                           : i == 2 ? text
                                                    : button))
            goto fail;
        created++;
        QuickMenuRebornSetWidgetSize(id, 0, 0, 0, 0);
        QuickMenuRebornSetWidgetColor(id, 1, 1, 1, 0);
        QuickMenuRebornAssignOnLoadHandler(i == 0 ? on_row_load : on_child_load, id);
        if (i == 0)
            QuickMenuRebornAssignOnDeleteHandler(on_menu_delete, id);
        if (i == 2)
            QuickMenuRebornSetWidgetLabel(id, lang->title);
        if (i == 1 || i == 3) {
            QuickMenuRebornSetWidgetLabel(id, i == 1 ? "-" : "+");
            QuickMenuRebornRegisterEventHanlder(id, QMR_BUTTON_RELEASE_ID, on_step,
                                                (void *)(intptr_t)(i == 1 ? -1 : 1));
        }
    }
    return SCE_KERNEL_START_SUCCESS;
fail:
    remove_widgets();
    return SCE_KERNEL_START_FAILED;
}

int module_stop(SceSize args, const void *argp) {
    (void)args;
    (void)argp;
    remove_widgets();
    return SCE_KERNEL_STOP_SUCCESS;
}
