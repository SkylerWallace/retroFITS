/* rebirth_ui.h: RebirthUI, public C ABI 1.2.
 *
 * Each mod links its own copy of the rebirth_ui static library. At runtime the copies in one game process find each
 * other and elect one active implementation (the highest version whose build checks pass); every client talks to it
 * through this table. See README.md.
 *
 * Rules: every struct starts with its size; a minor version only appends fields and table entries. Strings: UTF-8 for
 * ids and key names, UTF-16 for text the player sees. Callbacks run on the game thread unless stated otherwise.
 */
#ifndef REBIRTH_UI_H
#define REBIRTH_UI_H

#include <stdint.h>
#include <wchar.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RUI_ABI_MAJOR 1
#define RUI_ABI_MINOR 2

typedef uint32_t RuiRow;   /* 0 = none */
typedef uint32_t RuiPage;  /* 0 = none */

typedef enum RuiResult {
    RUI_OK = 0,
    RUI_E_VERSION = 1,   /* the active implementation doesn't have this entry */
    RUI_E_ARGS = 2,
    RUI_E_OFF = 3,       /* the framework is off (see status) */
    RUI_E_DUPLICATE = 4, /* a row with this id exists */
    RUI_E_THREAD = 5,
    RUI_E_STATE = 6,
    RUI_E_FULL = 7
} RuiResult;

typedef enum RuiReply { RUI_PASS = 0, RUI_HANDLED = 1, RUI_CLOSE = 2 } RuiReply;

typedef enum RuiIconKind { RUI_ICON_NONE = 0, RUI_ICON_IMAGE_SET = 1, RUI_ICON_TEXTURE = 2, RUI_ICON_BORROWED = 3 } RuiIconKind;

typedef struct RuiIcon {
    uint32_t kind;     /* RuiIconKind */
    const char* name;  /* "Icon_MateriaIcon", "/Game/...", "materia.weapon_skills" */
    int32_t index;     /* image set: SelectedIndex */
} RuiIcon;

typedef struct RuiKey {
    const char* name;  /* UE key name; "remove" = the game's Remove binding */
    uint8_t repeat;
} RuiKey;

typedef struct RuiPrompt {
    const char* key;
    const wchar_t* label;
} RuiPrompt;

typedef struct RuiRowCallbacks {
    uint32_t size;
    void* user;
    /* With the window's member: before the framework paints the row's cell, each time the game sets the cell up (the
     * list's build, scrolling, a member switch); and for each row on the list once per visit to the game's Set
     * Materia screen, as it starts its way back to the categories (Back on it, or straight back), which sets no cell
     * up. A value or chain entry set in that call shows at once, before the categories fade in. */
    void (*on_refresh)(void* user, RuiRow row, int32_t member);
    /* focused 1: the row got the highlight; 0: it lost it. For a RUI_ROWSPEC_GAME_SELECT row, on_focus(1) can come
     * again without an on_focus(0) in between, each time the game's select reruns on the row (focus_row, the highlight
     * coming back after the game's item list or Set Materia), so the client can reapply whatever the game's select
     * reset, such as its own prompts. Treat it as idempotent. Other rows hear it once per highlight. (1.3.1) */
    void (*on_focus)(void* user, RuiRow row, int32_t member, uint8_t focused);
    /* RUI_HANDLED: nothing more happens. RUI_PASS: the game's press runs as for the accessory row, so the game opens its
     * item list (for a page the client draws itself); when the game comes back to the list, the highlight returns to
     * this row. A row without on_press does nothing when pressed. */
    RuiReply (*on_press)(void* user, RuiRow row, int32_t member);
    RuiReply (*on_key)(void* user, RuiRow row, int32_t member, const RuiKey* key);
    /* Native clients, game thread: the row's cell after the framework set it up (text, icon, dimming). The framework
     * restores only what it changed itself when the list reuses the cell for another row. (1.1) */
    void (*on_setup_cell)(void* user, RuiRow row, int32_t member, void* cell);
} RuiRowCallbacks;

/* RuiRowSpec.flags */
#define RUI_ROWSPEC_GAME_SELECT 1u  /* selecting the row runs the game's select as for the accessory row (its prompts and
                                     * panels), then sets the row's header, instead of hiding the prompts. Each time
                                     * the game's select reruns on the row while it has the highlight, the client hears
                                     * on_focus(1) again, with no on_focus(0) before it (1.3.1; see on_focus) */

typedef struct RuiRowSpec {
    uint32_t size;
    const char* id;            /* stable, unique, reverse-domain: "caitgpt.materia-loadouts.loadouts" */
    const wchar_t* header;     /* header bar text while highlighted, or L"$menu_..." */
    RuiIcon icon;
    int32_t order;             /* vanilla rows are 0, 1, 2; mods use bands of 100 */
    const char* const* keys;   /* keys on_key wants while the row is highlighted; may be null */
    int32_t key_count;
    uint32_t flags;            /* RUI_ROWSPEC_* (1.1) */
    RuiRowCallbacks cb;        /* last: it grows by size */
} RuiRowSpec;

#define RUI_ROW_DIMMED   1u
#define RUI_ROW_EQUIPPED 2u
#define RUI_ROW_NEW      4u

typedef struct RuiPageRow {
    const wchar_t* title;
    const wchar_t* value;
    RuiIcon icon;
    uint32_t flags;
} RuiPageRow;

typedef struct RuiPageCallbacks {
    uint32_t size;
    void* user;
    void (*on_select)(void* user, RuiPage page, int32_t index);
    RuiReply (*on_press)(void* user, RuiPage page, int32_t index);
    RuiReply (*on_back)(void* user, RuiPage page);
    RuiReply (*on_key)(void* user, RuiPage page, const RuiKey* key);
    void (*on_member)(void* user, RuiPage page, int32_t member);
    void (*on_close)(void* user, RuiPage page);
    void (*on_setup_cell)(void* user, RuiPage page, int32_t index, void* cell); /* native clients only */
} RuiPageCallbacks;

#define RUI_PAGE_NO_GAME_PRESS 1u

/* 1.2: a row's entry on the gear chain, the curve of equipped gear beside the character (weapon, armour, accessory).
 * The entry is the game's own chain entry: the icon from the entry's image sets, one line of text, and an optional
 * row of materia sockets. Entries follow the curve in the rows' order, after the game's three and after any entry
 * another mod added itself. */
#define RUI_MAX_SOCKETS 8
#define RUI_ALL_MEMBERS (-1)

typedef struct RuiChainEntry {
    uint32_t size;
    RuiIcon icon;              /* RUI_ICON_IMAGE_SET: one of the entry icon's image sets, and its index */
    const wchar_t* text;       /* the line beside the icon ("Ex-SOLDIER: First Class"), at most 63 characters */
    int32_t socket_count;      /* 0: no socket row; at most RUI_MAX_SOCKETS */
    uint32_t linked;           /* bit k: sockets 2k and 2k + 1 are linked */
    const RuiIcon* sockets;    /* socket_count icons for what each socket holds (RUI_ICON_NONE: empty); may be null */
} RuiChainEntry;

/* Pages (1.2 implementation; the entries below were stubs before). A page lives in the game's own item list of
 * Materia & Equipment, so its transition, scrolling, focus, party scene and LT/RT stay the game's.
 *
 * open_page: only inside the row's on_press (game thread); RUI_E_STATE elsewhere, RUI_E_ARGS for RUI_PAGE_NO_GAME_PRESS
 *   (not supported). The framework then runs the game's press as for the accessory row, whatever on_press answers, and
 *   takes the list over when the game has built it. A page may start with no rows. If the game doesn't open its list
 *   (a busy moment), the page closes at once (on_close). One page at a time.
 * Every other page entry: game thread only (RUI_E_THREAD otherwise), applies at once, RUI_E_ARGS for a page that is
 *   closed or another client's.
 * set_page_rows: up to 64 rows (RUI_E_FULL); the cursor is clamped and the list's selection moves to it (on_select is
 *   not called for it). A row shows its title (Txt_Title), its value at the right (Txt_Num; none when empty), one image
 *   set of the game's item icon (RUI_ICON_IMAGE_SET by name, or RUI_ICON_BORROWED "materia.weapon_skills", or
 *   RUI_ICON_BORROWED "materia.empty_socket": the Materia panel's own empty socket; any other icon shows none),
 *   RUI_ROW_NEW the game's New mark, RUI_ROW_DIMMED 0.45 opacity. RUI_ROW_EQUIPPED shows nothing yet. The cursor's
 *   row is highlighted as the game's own. Every other part of the game's cell is hidden. Only the rows that differ
 *   from the last call are drawn again (the same rows with another cursor only move the highlight). On Back the
 *   list fades out with the page's rows; the framework puts the cells back for the game's own list.
 * set_page_info: the info panel's title and text. set_page_header: the list title (the row's header comes back at close).
 * set_page_prompts: RUI_E_STATE (the footer is one text the game writes itself; not supported yet).
 * swallow_keys: up to 8 UE key names ("Gamepad_FaceButton_Left", "G"; case ignored, under 48 chars) answered Handled
 *   while the page shows and reported to on_key (not repeats). Back is never swallowed: it goes to on_back.
 * on_back: RUI_HANDLED keeps the page (go up a level); RUI_PASS or RUI_CLOSE closes it and the game's Back closes its
 *   list. Repeats of Back are answered Handled without a call. A page without on_back closes on Back.
 * on_press: RUI_CLOSE closes the page and hands the list back to the game (its own rows).
 * on_member: the member changed (LT/RT), once per change. The game rebuilds its list for the member; the page takes it
 *   back with the rows it has (or the ones on_member sets).
 * on_close: always, once, however the page closed (Back, RUI_CLOSE, close_page, the window leaving its list).
 *   After it the highlight goes back to the page's row. Not called after rui_disconnect.
 * refresh_stats(member) / refresh_overview(): game thread with the window up: the window's own member select, which
 *   redraws Attributes (a page may be open) and, on the overview, its gear rows. Asked while the item list shows, the
 *   overview's gear rows are set up again as the list closes, before the game fades them in (the member list builds
 *   the overview afresh). refresh_overview stays RUI_OK elsewhere (the rows show at the game's next build, as in
 *   1.0/1.1).
 * A callback that faults turns the page's callbacks off (Back then closes it). */

typedef struct RuiApi {
    uint32_t size;
    uint16_t major, minor;
    const char* (*status)(void);   /* "ok" or why the framework is off */
    const char* (*version)(void);  /* "1.2.0 (from example.mod)": the active implementation */
    const char* (*build)(void);    /* "epic-1.005", "steam-1.005", or "" */
    RuiResult (*register_row)(const RuiRowSpec* spec, RuiRow* out);
    RuiResult (*unregister_row)(RuiRow row);
    RuiResult (*set_row_value)(RuiRow row, int32_t member, const wchar_t* text);  /* any thread */
    RuiResult (*set_row_enabled)(RuiRow row, int32_t member, uint8_t enabled);    /* any thread */
    RuiResult (*set_row_prompts)(RuiRow row, const RuiPrompt* prompts, int32_t count);
    RuiResult (*open_page)(RuiRow row, uint32_t flags, const RuiPageCallbacks* cb, RuiPage* out);
    RuiResult (*set_page_rows)(RuiPage page, const RuiPageRow* rows, int32_t count, int32_t cursor);
    RuiResult (*set_page_info)(RuiPage page, const wchar_t* title, const wchar_t* text);
    RuiResult (*set_page_header)(RuiPage page, const wchar_t* text);
    RuiResult (*set_page_prompts)(RuiPage page, const RuiPrompt* prompts, int32_t count);
    RuiResult (*swallow_keys)(RuiPage page, const char* const* keys, int32_t count);
    RuiResult (*close_page)(RuiPage page);
    RuiResult (*refresh_overview)(void);
    RuiResult (*refresh_stats)(int32_t member);
    void* (*window)(void);         /* native clients, game thread only */
    /* 1.1. Game thread: moves the category list's highlight to the row (it runs the row's select). RUI_E_STATE when the
     * list isn't showing the row, or when the row's select didn't run (the row isn't focused). */
    RuiResult (*focus_row)(RuiRow row);
    /* 1.2. Any thread: the row's chain entry for one member (0-7) or RUI_ALL_MEMBERS; a null entry removes it. A row
     * has no entry until it sets one. The chain shows the change at the screen's next update (member switch, list
     * navigation, a key, Set Materia's way back to the categories). RUI_E_ARGS: not the client's row, a bad member, or
     * an entry the chain can't show. */
    RuiResult (*set_chain_entry)(RuiRow row, int32_t member, const RuiChainEntry* entry);
} RuiApi;

/* Joins the process registry, takes part in the election and returns the API, or null when the framework is off for
 * this process or the active implementation is older than min_minor. rui_last_error() says why. Never call from
 * DllMain. client_id: the mod's stable id ("caitgpt.materia-loadouts"). */
const RuiApi* rui_connect(uint16_t major, uint16_t min_minor, const char* client_id, const char* client_version);

/* Drops this mod's rows; its callbacks are not called again. The module stays pinned. */
void rui_disconnect(void);

/* Why the last rui_connect returned null (this copy only). */
const char* rui_last_error(void);

/* This copy's own library version, "1.0.0". */
const char* rui_library_version(void);

#ifdef __cplusplus
}
#endif

#endif /* REBIRTH_UI_H */
