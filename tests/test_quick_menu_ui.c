#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/system_param.h>
#include <quickmenureborn/qm_reborn.h>
#include "quick_profile.h"
#include "quick_menu_visibility.h"

static struct Widget {
    widgetData data;
    char id[64], label[192];
    int parent, loaded;
    float width, height, opacity, y;
    VoidCallback on_load, on_delete;
    ECallback on_click;
    void *user;
} widgets[5];

static int count, menu_open, preference = 1, applied = VDC_WARM, status, changes, reject,
                             storage_reads, custom_available, requested = -1;
int module_start(SceSize, const void *);
int module_stop(SceSize, const void *);

static int find(const char *id) {
    for (int i = 0; i < count; i++)
        if (!strcmp(widgets[i].id, id))
            return i;
    assert(0);
    return -1;
}

static struct Widget *mut(const char *id) {
    struct Widget *w = &widgets[find(id)];
    /* Real QMR dereferences the actual widget when the menu is open. */
    assert(!menu_open || w->loaded);
    return w;
}

widgetData *QuickMenuRebornRegisterWidget(const char *id, const char *parent, QMRWidgetType type) {
    assert(!menu_open && count < 5);
    int p = parent ? find(parent) : -1;
    struct Widget *w = &widgets[count++];
    memset(w, 0, sizeof(*w));
    strcpy(w->id, id);
    w->parent = p;
    assert(type == button || type == plane || type == text);
    return &w->data;
}

widgetData *QuickMenuRebornRegisterWidgetFromStyleHash(const char *id, const char *parent,
                                                       const char *type, int style) {
    assert(count == 0 && !parent && !strcmp(type, "plane") && style == 0x26C7781E);
    return QuickMenuRebornRegisterWidget(id, parent, plane);
}

int QuickMenuRebornUnregisterWidget(const char *id) {
    assert(!menu_open && find(id) == count - 1);
    count--;
    return 0;
}

int QuickMenuRebornSetWidgetSize(const char *id, float w, float h, float z, float x) {
    (void)z;
    (void)x;
    struct Widget *p = mut(id);
    p->width = w;
    p->height = h;
    return 0;
}

int QuickMenuRebornSetWidgetPosition(const char *id, float x, float y, float z, float w) {
    (void)x;
    (void)z;
    (void)w;
    mut(id)->y = y;
    return 0;
}

int QuickMenuRebornSetWidgetColor(const char *id, float r, float g, float b, float a) {
    (void)r;
    (void)g;
    (void)b;
    mut(id)->opacity = a;
    return 0;
}

int QuickMenuRebornSetWidgetLabel(const char *id, const char *label) {
    snprintf(mut(id)->label, sizeof(widgets[0].label), "%s", label);
    return 0;
}

int QuickMenuRebornAssignOnLoadHandler(VoidCallback cb, const char *id) {
    mut(id)->on_load = cb;
    return 0;
}

int QuickMenuRebornAssignOnDeleteHandler(VoidCallback cb, const char *id) {
    mut(id)->on_delete = cb;
    return 0;
}

int QuickMenuRebornRegisterEventHanlder(const char *id, int32_t event, ECallback cb, void *user) {
    assert(event == QMR_BUTTON_RELEASE_ID);
    struct Widget *w = mut(id);
    w->on_click = cb;
    w->user = user;
    return 0;
}

int sceRegMgrGetKeyInt(const char *cat, const char *key, int *out) {
    (void)cat;
    (void)key;
    *out = SCE_SYSTEM_PARAM_LANG_ITALIAN;
    return 0;
}

int vdc_qm_visible(void) {
    assert(menu_open);
    storage_reads++;
    return preference;
}

int vdcGet(int key) {
    assert(menu_open && preference == 1);
    if (key == VDC_QUICK_PROFILE)
        return VDC_VALUE_BIAS + applied;
    if (key == VDC_QUICK_CUSTOM_AVAILABLE)
        return VDC_VALUE_BIAS + custom_available;
    assert(key == VDC_QUICK_STATUS);
    return VDC_VALUE_BIAS + status;
}

int vdcSet(int key, int value) {
    assert(menu_open && preference == 1 && key == VDC_QUICK_SELECT && value >= 0 && value <= 6);
    if (reject)
        return -1;
    assert(status != VDC_QUICK_PENDING);
    requested = value;
    status = VDC_QUICK_PENDING;
    changes++;
    return 0;
}

static void open_menu(int incomplete) {
    menu_open = 1;
    for (int i = 0; i < count; i++) {
        if (incomplete && i == count - 1)
            continue;
        widgets[i].loaded = 1;
        if (widgets[i].on_load)
            widgets[i].on_load(widgets[i].id);
    }
}

static void close_menu(void) {
    for (int i = 0; i < count; i++) {
        if (widgets[i].loaded && widgets[i].on_delete)
            widgets[i].on_delete(widgets[i].id);
        widgets[i].loaded = 0;
    }
    menu_open = 0;
}

static void click(int i) {
    assert(widgets[i].on_click);
    widgets[i].on_click(widgets[i].id, 0, QMR_BUTTON_RELEASE_ID, widgets[i].user);
}

static void assert_layout(int show) {
    assert(widgets[0].height == (show ? SCE_SEPARATOR_HEIGHT : 0));
    assert(widgets[0].opacity == show && widgets[0].parent == -1);
    assert(widgets[1].height == (show ? 76 : 0) && widgets[1].opacity == 0);
    for (int i = 2; i < count; i++) {
        assert(widgets[i].height == (show ? 64 : 0));
        assert(widgets[i].opacity == show && widgets[i].parent == 1);
    }
}

static void complete(void) {
    assert(status == VDC_QUICK_PENDING && requested >= 0);
    applied = requested;
    requested = -1;
    status = VDC_QUICK_APPLIED;
}

int main(void) {
    assert(module_start(0, 0) == 0 && count == 5 && !storage_reads);
    assert_layout(0);
    open_menu(0);
    assert(storage_reads == 1 && strstr(widgets[3].label, "Caldo"));
    assert_layout(1);
    assert(!strcmp(widgets[2].label, "-") && !strcmp(widgets[4].label, "+"));
    click(4);
    assert(requested == VDC_COOL && changes == 1 && applied == VDC_WARM);
    assert(strstr(widgets[3].label, "Freddo"));
    click(4);
    assert(changes == 1); /* Ignore rapid clicks until saved. */
    complete();
    click(4);
    assert(requested == VDC_VIVID);
    complete();
    click(4);
    assert(requested == VDC_NIGHT);
    complete();
    click(4);
    assert(requested == VDC_ORIGINAL);
    complete(); /* No custom. */
    click(2);
    assert(requested == VDC_NIGHT);
    complete();
    custom_available = 1;
    click(4);
    assert(requested == VDC_CUSTOM);
    complete();
    click(4);
    assert(requested == VDC_ORIGINAL);
    complete();
    click(2);
    assert(requested == VDC_CUSTOM);
    complete();
    click(2);
    assert(requested == VDC_NIGHT);
    complete();
    reject = 1;
    int n = changes;
    click(2);
    assert(changes == n && applied == VDC_NIGHT && strstr(widgets[3].label, "Riprova"));
    reject = 0;
    close_menu();
    preference = 0;
    open_menu(0);
    assert_layout(0);
    click(2);
    click(4);
    assert(changes == n);
    close_menu();
    preference = -1;
    open_menu(0);
    assert_layout(0);
    click(4);
    assert(changes == n);
    close_menu();
    preference = 1;
    open_menu(1);
    click(2);
    assert(changes == n);
    close_menu();
    open_menu(0);
    assert_layout(1);
    assert(strstr(widgets[3].label, "Notte"));
    close_menu();
    assert(module_stop(0, 0) == 0 && !count);
    puts(
        "PASS: native separator above one-row +/- selector, both directions, wrap, unavailable custom skipped, saved custom included, pending protection, hide/show, stale focus ignored");
    return 0;
}
