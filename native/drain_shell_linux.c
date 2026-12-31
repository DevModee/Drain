// Tray icon, menu, notices and single instance on Linux, over the session bus. Same contract as
// `drain_shell.c`: it decides nothing. The icon is a StatusNotifierItem and its menu a dbusmenu:
// KDE shows them on its own and GNOME through its AppIndicator extension, which Ubuntu brings.
// Without a bus or a tray Drain still works: opening it again shows the panel.
#define _GNU_SOURCE
#include <dbus/dbus.h>
#include <errno.h>
#include <malloc.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum {
    EV_LEFT = 1, EV_RIGHT = 2, EV_SHOW = 4, EV_WAKE = 8,
    EV_THEME = 16, EV_NOTICE = 32, EV_END = 64, EV_SCREEN = 128, EV_PICKED = 256,
};

#define ITEM_PATH "/StatusNotifierItem"
#define MENU_PATH "/MenuBar"
#define APP_PATH "/io/github/devmodee/Drain"
#define ITEM "org.kde.StatusNotifierItem"
#define WATCHER "org.kde.StatusNotifierWatcher"
#define MENU "com.canonical.dbusmenu"
#define APP "io.github.devmodee.Drain"
#define PROPS "org.freedesktop.DBus.Properties"
#define NOTES "org.freedesktop.Notifications"
#define PORTAL "org.freedesktop.portal.Desktop"

static DBusConnection *g_bus;
static int g_epoll = -1, g_poke = -1;
static uint32_t g_events;
static _Atomic bool g_wake;
static bool g_added;
static uint8_t *g_pixels;
static int32_t g_size;
static char g_tip[256], g_menu[2048];
static uint32_t g_revision = 1, g_note;
static int32_t g_choice;
static uint64_t g_click;
static char g_request[256], g_folder[4096];

static uint64_t micros(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000 + (uint64_t)t.tv_nsec / 1000;
}

static void copy(char *out, size_t cap, const uint8_t *from, size_t len) {
    if (len >= cap) for (len = cap - 1; len && (from[len] & 0xC0) == 0x80;) len--;
    memcpy(out, from, len);
    out[len] = 0;
    if (!dbus_validate_utf8(out, NULL)) out[0] = 0;
}

// Values

static void variant(DBusMessageIter *to, const char *type, const void *value) {
    DBusMessageIter v;
    dbus_message_iter_open_container(to, DBUS_TYPE_VARIANT, type, &v);
    dbus_message_iter_append_basic(&v, type[0], value);
    dbus_message_iter_close_container(to, &v);
}

static void entry(DBusMessageIter *dict, const char *key, const char *type, const void *value) {
    DBusMessageIter e;
    dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, NULL, &e);
    dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &key);
    variant(&e, type, value);
    dbus_message_iter_close_container(dict, &e);
}

static void pixmaps(DBusMessageIter *to, bool with) {
    DBusMessageIter list, one, bytes;
    dbus_message_iter_open_container(to, DBUS_TYPE_ARRAY, "(iiay)", &list);
    if (with && g_pixels) {
        const uint8_t *px = g_pixels;
        dbus_message_iter_open_container(&list, DBUS_TYPE_STRUCT, NULL, &one);
        dbus_message_iter_append_basic(&one, DBUS_TYPE_INT32, &g_size);
        dbus_message_iter_append_basic(&one, DBUS_TYPE_INT32, &g_size);
        dbus_message_iter_open_container(&one, DBUS_TYPE_ARRAY, "y", &bytes);
        dbus_message_iter_append_fixed_array(&bytes, DBUS_TYPE_BYTE, &px, g_size * g_size * 4);
        dbus_message_iter_close_container(&one, &bytes);
        dbus_message_iter_close_container(&list, &one);
    }
    dbus_message_iter_close_container(to, &list);
}

static const char *const ITEM_PROPS[] = { "Category", "Id", "Title", "Status", "WindowId", "IconName", "IconPixmap", "ToolTip", "ItemIsMenu", "Menu" };

// Adds the property as a variant. `false` if there is none with that name.
static bool item_prop(DBusMessageIter *to, const char *name) {
    static const char *const words[][2] = { { "Category", "ApplicationStatus" }, { "Id", "drain" }, { "Title", "Drain" }, { "Status", "Active" }, { "IconName", "" } };
    for (size_t i = 0; i < sizeof words / sizeof *words; i++) if (!strcmp(name, words[i][0])) { variant(to, "s", &words[i][1]); return true; }
    DBusMessageIter v, tip;
    if (!strcmp(name, "WindowId")) { dbus_int32_t zero = 0; variant(to, "i", &zero); return true; }
    if (!strcmp(name, "ItemIsMenu")) { dbus_bool_t no = FALSE; variant(to, "b", &no); return true; }
    if (!strcmp(name, "Menu")) { const char *path = MENU_PATH; variant(to, "o", &path); return true; }
    if (!strcmp(name, "IconPixmap")) {
        dbus_message_iter_open_container(to, DBUS_TYPE_VARIANT, "a(iiay)", &v);
        pixmaps(&v, true);
        dbus_message_iter_close_container(to, &v);
        return true;
    }
    if (!strcmp(name, "ToolTip")) {
        const char *none = "", *text = g_tip;
        dbus_message_iter_open_container(to, DBUS_TYPE_VARIANT, "(sa(iiay)ss)", &v);
        dbus_message_iter_open_container(&v, DBUS_TYPE_STRUCT, NULL, &tip);
        dbus_message_iter_append_basic(&tip, DBUS_TYPE_STRING, &none);
        pixmaps(&tip, false);
        dbus_message_iter_append_basic(&tip, DBUS_TYPE_STRING, &text);
        dbus_message_iter_append_basic(&tip, DBUS_TYPE_STRING, &none);
        dbus_message_iter_close_container(&v, &tip);
        dbus_message_iter_close_container(to, &v);
        return true;
    }
    return false;
}

static bool menu_prop(DBusMessageIter *to, const char *name) {
    if (!strcmp(name, "Version")) { dbus_uint32_t three = 3; variant(to, "u", &three); return true; }
    if (!strcmp(name, "Status")) { const char *s = "normal"; variant(to, "s", &s); return true; }
    if (!strcmp(name, "TextDirection")) { const char *s = "ltr"; variant(to, "s", &s); return true; }
    return false;
}

// Menu. Lines "id\ttext"; an empty line is a separator, with an id of its own past 100.

typedef struct { dbus_int32_t id; char label[160]; } Line;

static bool line_at(const char **at, int index, Line *out) {
    if (!**at) return false;
    size_t n = strcspn(*at, "\n");
    const char *tab = memchr(*at, '\t', n);
    out->id = tab ? atoi(*at) : 100 + index;
    out->label[0] = 0;
    if (tab) {
        // An underscore marks a shortcut in dbusmenu. The texts of Drain have none.
        copy(out->label, sizeof out->label, (const uint8_t *)tab + 1, n - (size_t)(tab + 1 - *at));
    }
    *at += n + ((*at)[n] == '\n');
    return true;
}

static void line_props(DBusMessageIter *to, const Line *l) {
    DBusMessageIter dict;
    const char *label = l->label, *separator = "separator";
    dbus_message_iter_open_container(to, DBUS_TYPE_ARRAY, "{sv}", &dict);
    if (l->id && l->label[0]) entry(&dict, "label", "s", &label);
    else if (l->id) entry(&dict, "type", "s", &separator);
    else { const char *sub = "submenu"; entry(&dict, "children-display", "s", &sub); }
    dbus_message_iter_close_container(to, &dict);
}

static void layout(DBusMessageIter *to, dbus_int32_t parent, dbus_int32_t depth) {
    DBusMessageIter node, kids, v, kid, none;
    Line root = { parent, "" };
    dbus_message_iter_open_container(to, DBUS_TYPE_STRUCT, NULL, &node);
    dbus_message_iter_append_basic(&node, DBUS_TYPE_INT32, &parent);
    line_props(&node, &root);
    dbus_message_iter_open_container(&node, DBUS_TYPE_ARRAY, "v", &kids);
    const char *at = g_menu;
    Line l;
    for (int i = 0; !parent && depth && line_at(&at, i, &l); i++) {
        dbus_message_iter_open_container(&kids, DBUS_TYPE_VARIANT, "(ia{sv}av)", &v);
        dbus_message_iter_open_container(&v, DBUS_TYPE_STRUCT, NULL, &kid);
        dbus_message_iter_append_basic(&kid, DBUS_TYPE_INT32, &l.id);
        line_props(&kid, &l);
        dbus_message_iter_open_container(&kid, DBUS_TYPE_ARRAY, "v", &none);
        dbus_message_iter_close_container(&kid, &none);
        dbus_message_iter_close_container(&v, &kid);
        dbus_message_iter_close_container(&kids, &v);
    }
    dbus_message_iter_close_container(&node, &kids);
    dbus_message_iter_close_container(to, &node);
}

static void chosen(DBusMessageIter *args) {
    dbus_int32_t id = 0;
    const char *what = "";
    if (dbus_message_iter_get_arg_type(args) != DBUS_TYPE_INT32) return;
    dbus_message_iter_get_basic(args, &id);
    if (!dbus_message_iter_next(args) || dbus_message_iter_get_arg_type(args) != DBUS_TYPE_STRING) return;
    dbus_message_iter_get_basic(args, &what);
    if (strcmp(what, "clicked") || id <= 0 || id >= 100) return;
    g_choice = id;
    g_click = micros();
    g_events |= EV_RIGHT;
}

static void send(DBusMessage *m) {
    if (!m) return;
    dbus_connection_send(g_bus, m, NULL);
    dbus_message_unref(m);
}

static void signal_of(const char *path, const char *interface, const char *name) {
    if (g_bus) send(dbus_message_new_signal(path, interface, name));
}

// Answers the calls of the tray.

static DBusHandlerResult answer_props(DBusMessage *m, const char *interface, const char *const *names, size_t count, bool (*get)(DBusMessageIter *, const char *)) {
    DBusMessageIter in, out, dict, e;
    const char *asked = "", *name = "";
    dbus_message_iter_init(m, &in);
    if (dbus_message_iter_get_arg_type(&in) == DBUS_TYPE_STRING) dbus_message_iter_get_basic(&in, &asked);
    if (strcmp(asked, interface)) return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    DBusMessage *r = dbus_message_new_method_return(m);
    dbus_message_iter_init_append(r, &out);
    if (dbus_message_is_method_call(m, PROPS, "GetAll")) {
        dbus_message_iter_open_container(&out, DBUS_TYPE_ARRAY, "{sv}", &dict);
        for (size_t i = 0; i < count; i++) {
            dbus_message_iter_open_container(&dict, DBUS_TYPE_DICT_ENTRY, NULL, &e);
            dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &names[i]);
            get(&e, names[i]);
            dbus_message_iter_close_container(&dict, &e);
        }
        dbus_message_iter_close_container(&out, &dict);
    } else {
        if (dbus_message_iter_next(&in) && dbus_message_iter_get_arg_type(&in) == DBUS_TYPE_STRING) dbus_message_iter_get_basic(&in, &name);
        if (!dbus_message_is_method_call(m, PROPS, "Get") || !get(&out, name)) {
            dbus_message_unref(r);
            r = dbus_message_new_error(m, DBUS_ERROR_UNKNOWN_PROPERTY, "No such property");
        }
    }
    send(r);
    return DBUS_HANDLER_RESULT_HANDLED;
}

static DBusHandlerResult on_item(DBusConnection *c, DBusMessage *m, void *u) {
    (void)c; (void)u;
    if (dbus_message_has_interface(m, PROPS)) return answer_props(m, ITEM, ITEM_PROPS, sizeof ITEM_PROPS / sizeof *ITEM_PROPS, item_prop);
    if (!dbus_message_has_interface(m, ITEM)) return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    if (dbus_message_has_member(m, "Activate") || dbus_message_has_member(m, "SecondaryActivate")) { g_click = micros(); g_events |= EV_LEFT; }
    // The tray draws the menu by itself from `MENU_PATH`.
    send(dbus_message_new_method_return(m));
    return DBUS_HANDLER_RESULT_HANDLED;
}

static DBusHandlerResult on_menu(DBusConnection *c, DBusMessage *m, void *u) {
    static const char *const names[] = { "Version", "Status", "TextDirection" };
    (void)c; (void)u;
    if (dbus_message_has_interface(m, PROPS)) return answer_props(m, MENU, names, 3, menu_prop);
    if (!dbus_message_has_interface(m, MENU)) return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    DBusMessageIter in, out, list, item;
    DBusMessage *r = dbus_message_new_method_return(m);
    dbus_message_iter_init(m, &in);
    dbus_message_iter_init_append(r, &out);
    if (dbus_message_has_member(m, "GetLayout")) {
        dbus_int32_t parent = 0, depth = -1;
        if (dbus_message_iter_get_arg_type(&in) == DBUS_TYPE_INT32) dbus_message_iter_get_basic(&in, &parent);
        if (dbus_message_iter_next(&in) && dbus_message_iter_get_arg_type(&in) == DBUS_TYPE_INT32) dbus_message_iter_get_basic(&in, &depth);
        dbus_message_iter_append_basic(&out, DBUS_TYPE_UINT32, &g_revision);
        layout(&out, parent, depth);
    } else if (dbus_message_has_member(m, "GetGroupProperties")) {
        dbus_int32_t want[64], count = 0;
        if (dbus_message_iter_get_arg_type(&in) == DBUS_TYPE_ARRAY) {
            dbus_message_iter_recurse(&in, &item);
            while (count < 64 && dbus_message_iter_get_arg_type(&item) == DBUS_TYPE_INT32) { dbus_message_iter_get_basic(&item, &want[count++]); dbus_message_iter_next(&item); }
        }
        dbus_message_iter_open_container(&out, DBUS_TYPE_ARRAY, "(ia{sv})", &list);
        const char *at = g_menu;
        Line l;
        for (int i = 0; line_at(&at, i, &l); i++) {
            bool in_list = !count;
            for (dbus_int32_t k = 0; k < count; k++) in_list |= want[k] == l.id;
            if (!in_list) continue;
            dbus_message_iter_open_container(&list, DBUS_TYPE_STRUCT, NULL, &item);
            dbus_message_iter_append_basic(&item, DBUS_TYPE_INT32, &l.id);
            line_props(&item, &l);
            dbus_message_iter_close_container(&list, &item);
        }
        dbus_message_iter_close_container(&out, &list);
    } else if (dbus_message_has_member(m, "Event")) {
        chosen(&in);
    } else if (dbus_message_has_member(m, "EventGroup")) {
        if (dbus_message_iter_get_arg_type(&in) == DBUS_TYPE_ARRAY) {
            dbus_message_iter_recurse(&in, &list);
            while (dbus_message_iter_get_arg_type(&list) == DBUS_TYPE_STRUCT) { dbus_message_iter_recurse(&list, &item); chosen(&item); dbus_message_iter_next(&list); }
        }
        dbus_message_iter_open_container(&out, DBUS_TYPE_ARRAY, "i", &list);
        dbus_message_iter_close_container(&out, &list);
    } else if (dbus_message_has_member(m, "AboutToShow")) {
        dbus_bool_t no = FALSE;
        dbus_message_iter_append_basic(&out, DBUS_TYPE_BOOLEAN, &no);
    } else if (dbus_message_has_member(m, "AboutToShowGroup")) {
        for (int i = 0; i < 2; i++) { dbus_message_iter_open_container(&out, DBUS_TYPE_ARRAY, "i", &list); dbus_message_iter_close_container(&out, &list); }
    } else {
        dbus_message_unref(r);
        r = dbus_message_new_error(m, DBUS_ERROR_UNKNOWN_METHOD, "No such method");
    }
    send(r);
    return DBUS_HANDLER_RESULT_HANDLED;
}

static DBusHandlerResult on_app(DBusConnection *c, DBusMessage *m, void *u) {
    (void)c; (void)u;
    if (!dbus_message_is_method_call(m, APP, "Show")) return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    g_click = micros();
    g_events |= EV_SHOW;
    send(dbus_message_new_method_return(m));
    return DBUS_HANDLER_RESULT_HANDLED;
}

static void joined(DBusPendingCall *p, void *u) {
    (void)u;
    DBusMessage *r = dbus_pending_call_steal_reply(p);
    g_added = r && dbus_message_get_type(r) != DBUS_MESSAGE_TYPE_ERROR;
    if (r) dbus_message_unref(r);
}

// Adds the icon to the tray, now or when one shows up.
static void join_tray(void) {
    DBusPendingCall *p = NULL;
    const char *me = dbus_bus_get_unique_name(g_bus);
    DBusMessage *m = dbus_message_new_method_call(WATCHER, "/StatusNotifierWatcher", WATCHER, "RegisterStatusNotifierItem");
    if (!m) return;
    dbus_message_append_args(m, DBUS_TYPE_STRING, &me, DBUS_TYPE_INVALID);
    if (dbus_connection_send_with_reply(g_bus, m, &p, 3000) && p) { dbus_pending_call_set_notify(p, joined, NULL, NULL); dbus_pending_call_unref(p); }
    dbus_message_unref(m);
}

static int hex(char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }

// Answer of the folder picker: the first address of `uris`.
static void picked(DBusMessage *m) {
    DBusMessageIter in, dict, e, v, uris;
    dbus_uint32_t status = 1;
    g_folder[0] = 0;
    dbus_message_iter_init(m, &in);
    if (dbus_message_iter_get_arg_type(&in) == DBUS_TYPE_UINT32) dbus_message_iter_get_basic(&in, &status);
    if (!status && dbus_message_iter_next(&in) && dbus_message_iter_get_arg_type(&in) == DBUS_TYPE_ARRAY) {
        for (dbus_message_iter_recurse(&in, &dict); dbus_message_iter_get_arg_type(&dict) == DBUS_TYPE_DICT_ENTRY; dbus_message_iter_next(&dict)) {
            const char *key = "", *uri = "";
            dbus_message_iter_recurse(&dict, &e);
            dbus_message_iter_get_basic(&e, &key);
            if (strcmp(key, "uris") || !dbus_message_iter_next(&e)) continue;
            dbus_message_iter_recurse(&e, &v);
            if (dbus_message_iter_get_arg_type(&v) != DBUS_TYPE_ARRAY) continue;
            dbus_message_iter_recurse(&v, &uris);
            if (dbus_message_iter_get_arg_type(&uris) != DBUS_TYPE_STRING) continue;
            dbus_message_iter_get_basic(&uris, &uri);
            if (strncmp(uri, "file:///", 8)) continue;
            size_t n = 0;
            for (const char *p = uri + 7; *p && n + 1 < sizeof g_folder; p++) {
                if (*p == '%' && hex(p[1]) >= 0 && hex(p[2]) >= 0) { g_folder[n++] = (char)(hex(p[1]) * 16 + hex(p[2])); p += 2; }
                else g_folder[n++] = *p;
            }
            g_folder[n] = 0;
        }
    }
    g_request[0] = 0;
    g_events |= EV_PICKED;
}

static DBusHandlerResult on_signal(DBusConnection *c, DBusMessage *m, void *u) {
    (void)c; (void)u;
    if (dbus_message_is_signal(m, DBUS_INTERFACE_DBUS, "NameOwnerChanged")) {
        const char *name = "", *old = "", *owner = "";
        if (dbus_message_get_args(m, NULL, DBUS_TYPE_STRING, &name, DBUS_TYPE_STRING, &old, DBUS_TYPE_STRING, &owner, DBUS_TYPE_INVALID) && !strcmp(name, WATCHER)) {
            g_added = false;
            if (owner[0]) join_tray();
        }
    } else if (dbus_message_is_signal(m, NOTES, "ActionInvoked")) {
        dbus_uint32_t id = 0;
        const char *key = "";
        if (dbus_message_get_args(m, NULL, DBUS_TYPE_UINT32, &id, DBUS_TYPE_STRING, &key, DBUS_TYPE_INVALID) && id == g_note) g_events |= EV_NOTICE;
    } else if (g_request[0] && dbus_message_is_signal(m, "org.freedesktop.portal.Request", "Response") && dbus_message_has_path(m, g_request)) {
        picked(m);
    } else if (dbus_message_is_signal(m, DBUS_INTERFACE_LOCAL, "Disconnected")) {
        g_events |= EV_END;
    }
    return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
}

static void listen_to(int fd) {
    struct epoll_event e = { .events = EPOLLIN };
    if (fd >= 0) (void)epoll_ctl(g_epoll, EPOLL_CTL_ADD, fd, &e);
}

// 0 = open, 1 = there was one already and it was told, -1 = error. `key` tells data folders apart.
int32_t drain_shell_open(const uint8_t *key, size_t key_len) {
    static const DBusObjectPathVTable item = { .message_function = on_item }, menu = { .message_function = on_menu }, app = { .message_function = on_app };
    char k[64], name[128];
    copy(k, sizeof k, key, key_len);
    // A step of a bus name cannot start with a digit.
    snprintf(name, sizeof name, APP ".k%s", k);
    g_epoll = epoll_create1(EPOLL_CLOEXEC);
    g_poke = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (g_epoll < 0 || g_poke < 0) return -1;
    listen_to(g_poke);
    dbus_threads_init_default();
    g_bus = dbus_bus_get_private(DBUS_BUS_SESSION, NULL);
    if (!g_bus) { fprintf(stderr, "drain: no session bus, so no tray icon\n"); return 0; }
    dbus_connection_set_exit_on_disconnect(g_bus, FALSE);
    int owner = dbus_bus_request_name(g_bus, name, DBUS_NAME_FLAG_DO_NOT_QUEUE, NULL);
    if (owner == DBUS_REQUEST_NAME_REPLY_EXISTS) {
        DBusMessage *m = dbus_message_new_method_call(name, APP_PATH, APP, "Show");
        DBusMessage *r = m ? dbus_connection_send_with_reply_and_block(g_bus, m, 3000, NULL) : NULL;
        if (r) dbus_message_unref(r);
        if (m) dbus_message_unref(m);
        dbus_connection_close(g_bus);
        dbus_connection_unref(g_bus);
        g_bus = NULL;
        return 1;
    }
    int fd = -1;
    if (dbus_connection_get_unix_fd(g_bus, &fd)) listen_to(fd);
    dbus_connection_register_object_path(g_bus, ITEM_PATH, &item, NULL);
    dbus_connection_register_object_path(g_bus, MENU_PATH, &menu, NULL);
    dbus_connection_register_object_path(g_bus, APP_PATH, &app, NULL);
    dbus_connection_add_filter(g_bus, on_signal, NULL, NULL);
    dbus_bus_add_match(g_bus, "type='signal',sender='org.freedesktop.DBus',member='NameOwnerChanged',arg0='" WATCHER "'", NULL);
    dbus_bus_add_match(g_bus, "type='signal',interface='" NOTES "',member='ActionInvoked'", NULL);
    dbus_bus_add_match(g_bus, "type='signal',interface='org.freedesktop.portal.Request',member='Response'", NULL);
    return 0;
}

void drain_shell_close(void) {
    if (g_bus) { dbus_connection_flush(g_bus); dbus_connection_close(g_bus); dbus_connection_unref(g_bus); }
    if (g_epoll >= 0) close(g_epoll);
    if (g_poke >= 0) close(g_poke);
    free(g_pixels);
    g_bus = NULL; g_pixels = NULL; g_epoll = g_poke = -1;
}

uint32_t drain_shell_events(void) {
    uint64_t n;
    if (g_poke >= 0) while (read(g_poke, &n, sizeof n) == sizeof n) {}
    if (atomic_exchange(&g_wake, false)) g_events |= EV_WAKE;
    if (g_bus) {
        dbus_connection_read_write(g_bus, 0);
        while (dbus_connection_dispatch(g_bus) == DBUS_DISPATCH_DATA_REMAINS) {}
        dbus_connection_flush(g_bus);
    }
    // Programs opened with `browse` leave nothing behind.
    while (waitpid(-1, NULL, WNOHANG) > 0) {}
    uint32_t e = g_events;
    g_events = 0;
    return e;
}

int32_t drain_shell_fd(void) { return g_epoll; }

// The worker thread calls it when it leaves something to show.
void drain_shell_wake(void) {
    uint64_t one = 1;
    atomic_store(&g_wake, true);
    if (g_poke >= 0) (void)!write(g_poke, &one, sizeof one);
}

// Waits with no window open. Sleeps until an event arrives or the time runs out.
void drain_shell_wait(uint32_t ms) {
    struct epoll_event e;
    if (g_events || atomic_load(&g_wake) || (g_bus && dbus_connection_get_dispatch_status(g_bus) == DBUS_DISPATCH_DATA_REMAINS)) return;
    if (g_bus) dbus_connection_flush(g_bus);
    (void)epoll_wait(g_epoll, &e, 1, ms ? (int)ms : -1);
}

int32_t drain_shell_icon_size(void) { return 32; }

// Straight-alpha `rgba`, `size` by `size`. The tray wants ARGB in network order.
int32_t drain_shell_icon(const uint8_t *rgba, size_t len, int32_t size, const uint8_t *tip, size_t tip_len) {
    if (size < 8 || size > 256 || len != (size_t)size * (size_t)size * 4) return 0;
    uint8_t *px = malloc(len);
    if (!px) return 0;
    for (size_t i = 0; i < len; i += 4) { px[i] = rgba[i + 3]; memcpy(px + i + 1, rgba + i, 3); }
    bool first = !g_pixels;
    free(g_pixels);
    g_pixels = px;
    g_size = size;
    copy(g_tip, sizeof g_tip, tip, tip_len);
    if (!g_bus) return 0;
    if (first) join_tray();
    signal_of(ITEM_PATH, ITEM, "NewIcon");
    signal_of(ITEM_PATH, ITEM, "NewToolTip");
    return 1;
}

static void noted(DBusPendingCall *p, void *u) {
    (void)u;
    DBusMessage *r = dbus_pending_call_steal_reply(p);
    if (r) { (void)dbus_message_get_args(r, NULL, DBUS_TYPE_UINT32, &g_note, DBUS_TYPE_INVALID); dbus_message_unref(r); }
}

void drain_shell_notice(const uint8_t *title, size_t title_len, const uint8_t *body, size_t body_len) {
    char t[128], b[512];
    const char *app = "Drain", *icon = "drain", *head = t, *text = b, *action = "default", *label = "Open";
    dbus_int32_t wait = -1;
    if (!g_bus) return;
    copy(t, sizeof t, title, title_len);
    copy(b, sizeof b, body, body_len);
    DBusMessage *m = dbus_message_new_method_call(NOTES, "/org/freedesktop/Notifications", NOTES, "Notify");
    if (!m) return;
    DBusMessageIter out, list;
    dbus_message_iter_init_append(m, &out);
    dbus_message_iter_append_basic(&out, DBUS_TYPE_STRING, &app);
    // The one from before is replaced.
    dbus_message_iter_append_basic(&out, DBUS_TYPE_UINT32, &g_note);
    dbus_message_iter_append_basic(&out, DBUS_TYPE_STRING, &icon);
    dbus_message_iter_append_basic(&out, DBUS_TYPE_STRING, &head);
    dbus_message_iter_append_basic(&out, DBUS_TYPE_STRING, &text);
    dbus_message_iter_open_container(&out, DBUS_TYPE_ARRAY, "s", &list);
    dbus_message_iter_append_basic(&list, DBUS_TYPE_STRING, &action);
    dbus_message_iter_append_basic(&list, DBUS_TYPE_STRING, &label);
    dbus_message_iter_close_container(&out, &list);
    dbus_message_iter_open_container(&out, DBUS_TYPE_ARRAY, "{sv}", &list);
    dbus_message_iter_close_container(&out, &list);
    dbus_message_iter_append_basic(&out, DBUS_TYPE_INT32, &wait);
    DBusPendingCall *p = NULL;
    if (dbus_connection_send_with_reply(g_bus, m, &p, 5000) && p) { dbus_pending_call_set_notify(p, noted, NULL, NULL); dbus_pending_call_unref(p); }
    dbus_message_unref(m);
}

// Panels are dark on almost every desktop, and there is no common way to ask.
int32_t drain_shell_light(void) { return 0; }
int32_t drain_shell_reduced(void) { return 0; }

void drain_shell_offer(const uint8_t *items, size_t len) {
    char next[sizeof g_menu];
    dbus_int32_t root = 0;
    copy(next, sizeof next, items, len);
    if (!strcmp(next, g_menu)) return;
    strcpy(g_menu, next);
    g_revision++;
    DBusMessage *m = g_bus ? dbus_message_new_signal(MENU_PATH, MENU, "LayoutUpdated") : NULL;
    if (!m) return;
    dbus_message_append_args(m, DBUS_TYPE_UINT32, &g_revision, DBUS_TYPE_INT32, &root, DBUS_TYPE_INVALID);
    send(m);
}

// The tray already showed the menu. Returns what was chosen in it.
int32_t drain_shell_menu(const uint8_t *items, size_t len) {
    (void)items; (void)len;
    int32_t id = g_choice;
    g_choice = 0;
    return id;
}

// The window manager places the panel: Wayland does not let a program choose.
int32_t drain_shell_place(int32_t *out, size_t n) {
    for (size_t i = 0; i < n; i++) out[i] = 0;
    if (n >= 9) out[8] = 96;
    return 0;
}

int32_t drain_shell_dress(void) { return 1; }
void drain_shell_cores(int32_t few) { (void)few; }
int64_t drain_shell_since_click(void) { return g_click ? (int64_t)(micros() - g_click) : -1; }

void drain_shell_trim(void) {
#if defined(__GLIBC__)
    malloc_trim(0);
#endif
}

// Start at sign in: a desktop entry of its own. mode 0 = ask, 1 = set, 2 = remove.
int32_t drain_shell_autostart(int32_t mode) {
    char exe[2048], dir[2048], path[2100], want[2400], now[2400] = "";
    const char *config = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
    ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n <= 0 || (size_t)n >= sizeof exe - 1) return -1;
    exe[n] = 0;
    // Quoted, these would need escaping that not every desktop understands.
    if (strpbrk(exe, "\"\\`$%\n")) return -1;
    if (config && config[0] == '/') n = snprintf(dir, sizeof dir, "%s", config);
    else if (home && home[0] == '/') n = snprintf(dir, sizeof dir, "%s/.config", home);
    else return -1;
    if (n < 0 || (size_t)n >= sizeof dir - 12) return -1;
    (void)mkdir(dir, 0700);
    strcat(dir, "/autostart");
    snprintf(path, sizeof path, "%s/drain.desktop", dir);
    if (mode == 2) return !unlink(path) || errno == ENOENT ? 0 : -1;
    snprintf(want, sizeof want, "[Desktop Entry]\nType=Application\nName=Drain\nIcon=drain\nExec=\"%s\" --tray\n", exe);
    FILE *f = fopen(path, mode == 1 ? "w" : "r");
    if (mode != 1 && !f) return 0;
    if (mode == 1 && !f) { (void)mkdir(dir, 0700); f = fopen(path, "w"); }
    if (!f) return -1;
    if (mode == 1) {
        bool ok = fputs(want, f) >= 0;
        return (fclose(f) == 0) && ok ? 1 : -1;
    }
    size_t got = fread(now, 1, sizeof now - 1, f);
    now[got] = 0;
    fclose(f);
    return !strcmp(now, want) ? 1 : 0;
}

static bool run(char *const args[]) {
    pid_t child = fork();
    if (child) return child > 0;
    setsid();
    execvp(args[0], args);
    _exit(127);
}

// Opens an address, or shows a file in its folder. 1 if somebody took the request.
int32_t drain_shell_browse(const uint8_t *target, size_t len, int32_t folder) {
    char t[4096];
    if (!len || len >= sizeof t) return 0;
    copy(t, sizeof t, target, len);
    if (folder ? t[0] != '/' : strncmp(t, "https://", 8) != 0) return 0;
    if (folder) {
        char *cut = strrchr(t, '/');
        cut[cut == t] = 0;
    }
    return run((char *[]){ "xdg-open", t, NULL }) ? 1 : 0;
}

// Asks the desktop portal for a folder. The answer comes as an event.
int32_t drain_shell_pick(const uint8_t *title, size_t title_len, const uint8_t *ok, size_t ok_len) {
    char t[256], o[64];
    const char *head = t, *accept = o, *parent = "", *path = "";
    dbus_bool_t yes = TRUE;
    if (!g_bus || g_request[0]) return g_bus ? 1 : 0;
    copy(t, sizeof t, title, title_len);
    copy(o, sizeof o, ok, ok_len);
    DBusMessage *m = dbus_message_new_method_call(PORTAL, "/org/freedesktop/portal/desktop", "org.freedesktop.portal.FileChooser", "OpenFile");
    if (!m) return 0;
    DBusMessageIter out, dict;
    dbus_message_iter_init_append(m, &out);
    dbus_message_iter_append_basic(&out, DBUS_TYPE_STRING, &parent);
    dbus_message_iter_append_basic(&out, DBUS_TYPE_STRING, &head);
    dbus_message_iter_open_container(&out, DBUS_TYPE_ARRAY, "{sv}", &dict);
    entry(&dict, "directory", "b", &yes);
    entry(&dict, "accept_label", "s", &accept);
    dbus_message_iter_close_container(&out, &dict);
    DBusMessage *r = dbus_connection_send_with_reply_and_block(g_bus, m, 5000, NULL);
    dbus_message_unref(m);
    if (!r) return 0;
    bool good = dbus_message_get_args(r, NULL, DBUS_TYPE_OBJECT_PATH, &path, DBUS_TYPE_INVALID) && strlen(path) < sizeof g_request;
    if (good) strcpy(g_request, path);
    dbus_message_unref(r);
    return good ? 1 : 0;
}

int32_t drain_shell_picked(uint8_t *out, size_t cap, uint64_t *used) {
    size_t n = strlen(g_folder);
    *used = 0;
    if (!n || n > cap) return 0;
    memcpy(out, g_folder, n);
    *used = n;
    g_folder[0] = 0;
    return 1;
}
