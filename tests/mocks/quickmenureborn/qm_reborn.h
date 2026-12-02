#ifndef TEST_QM_REBORN_H
#define TEST_QM_REBORN_H
#include <stdint.h>
/* Test doubles for the subset of the public V2.5 SDK API used by VDC. */
#define QMR_BUTTON_RELEASE_ID 0x10000008
#define SCE_PLANE_WIDTH 835.0f
#define SCE_SEPARATOR_HEIGHT 20.0f
#define BUTTON_HANDLER(name) void name(const char *id, int32_t hash, int32_t eventId, void *userDat)
#define ONLOAD_HANDLER(name) void name(const char *id)

typedef enum { button, check_box, text, plane } QMRWidgetType;

typedef void (*ECallback)(const char *, int32_t, int32_t, void *);
typedef void (*VoidCallback)(const char *);

typedef struct {
    int reserved;
} widgetData;

widgetData *QuickMenuRebornRegisterWidget(const char *, const char *, QMRWidgetType);
widgetData *QuickMenuRebornRegisterWidgetFromStyleHash(const char *, const char *, const char *,
                                                       int);
int QuickMenuRebornUnregisterWidget(const char *);
int QuickMenuRebornSetWidgetSize(const char *, float, float, float, float);
int QuickMenuRebornSetWidgetPosition(const char *, float, float, float, float);
int QuickMenuRebornSetWidgetColor(const char *, float, float, float, float);
int QuickMenuRebornSetWidgetLabel(const char *, const char *);
int QuickMenuRebornAssignOnLoadHandler(VoidCallback, const char *);
int QuickMenuRebornAssignOnDeleteHandler(VoidCallback, const char *);
int QuickMenuRebornRegisterEventHanlder(const char *, int32_t, ECallback, void *);
#endif
