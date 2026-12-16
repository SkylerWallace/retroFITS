#pragma once
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// For process-lifetime native modules. Register an immutable static descriptor
// once at startup. Registration retains pointers but never invokes callbacks.
// Indices are zero-based. All callbacks run synchronously and must not throw.
enum { RF_SETTINGS_PAGE_V1 = 1, RF_PAGE_TOGGLE = 1, RF_PAGE_DROPDOWN = 2,
       RF_PAGE_RESTART = 4, RF_PAGE_TITLE_LAST = 8 };

// -1 queries the displayed index. Other inputs execute the selected action.
// Return the new displayed index or -1 on failure. Optional help is UTF-16.
typedef int (*RF_PageAction)(int choice, const wchar_t* folder, wchar_t* help, uint32_t capacity);
typedef struct RF_PageField {
    const wchar_t *id, *label, *help;
    uint32_t flags;
    const wchar_t* const* choices;
    uint32_t count, initial;
    RF_PageAction action;
    uint32_t folderMask, immediateMask; // bit i selects choice i
} RF_PageField;

typedef struct RF_SettingsPage {
    uint32_t size, version;
    const wchar_t *id, *name, *description, *author, *productVersion, *icon;
    const RF_PageField* fields; // preferences first, then actions
    uint32_t preferences, count;
    int (*read)(int* values, uint32_t count);
    int (*save)(const int* before, const int* after, uint32_t count);
} RF_SettingsPage;

typedef int (*RF_RegisterPage)(const RF_SettingsPage* page);
int RF_RegisterSettingsPage(const RF_SettingsPage* page);

#ifdef __cplusplus
}
#endif
