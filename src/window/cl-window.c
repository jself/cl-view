// cl-window: the cl web UI in its own desktop window (GTK 4 + WebKitGTK 6).
//
//   cl-window <url> <data dir>
//
// `cl window` starts it; it isn't meant to be run by hand. The web view has
// no browser shortcuts of its own, so keys like Ctrl+W, Ctrl+T, Ctrl+L and
// Ctrl+R reach the page (the terminal). Ctrl+Q doesn't quit either: an
// opened session's terminal takes it (and Alt+Q) as "back to the board".
// The window's own keys use Ctrl+Shift: R reloads, +/-/0 zoom, I opens
// the web inspector. F5 reloads too, as in a browser, and Ctrl+F5 or
// Shift+F5 reloads past the cache; a terminal never sees F5.
//
// Cookies (the sign-in) and local storage live in <data dir>, and the window
// remembers its page, size and zoom there, so reopening it comes back to the
// same place. One window per user: a second launch raises the first.
//
// While the window isn't focused, something new in the board's Needs You (a
// flag or an alert it hasn't seen before) asks for attention: KDE highlights its taskbar entry,
// other desktops do what they do for an app that wants you. The page checks
// /api/needs every few seconds, so the sign-in comes along (add_needs_script).
#include <gtk/gtk.h>
#include <webkit/webkit.h>

#define APP_ID "io.github.jself.cl"

static const char *start_url;
static const char *data_dir;
static char *origin; // scheme://host:port of start_url
static GtkWindow *window;
static WebKitWebView *view;

static char *state_path(void) { return g_build_filename(data_dir, "window.ini", NULL); }

static char *origin_of(const char *uri) {
    GUri *u = g_uri_parse(uri, G_URI_FLAGS_NONE, NULL);
    if (!u) return g_strdup("");
    char *o = g_strdup_printf("%s://%s:%d", g_uri_get_scheme(u), g_uri_get_host(u) ? g_uri_get_host(u) : "", g_uri_get_port(u));
    g_uri_unref(u);
    return o;
}

static gboolean same_origin(const char *uri) {
    char *o = origin_of(uri);
    gboolean same = g_str_equal(o, origin);
    g_free(o);
    return same;
}

static void open_outside(const char *uri) {
    GtkUriLauncher *l = gtk_uri_launcher_new(uri);
    gtk_uri_launcher_launch(l, window, NULL, NULL, NULL);
    g_object_unref(l);
}

// A new window's URI, if it's one to hand to the browser. An empty or
// about:blank one (window.open() with no URL, filled in afterwards) isn't.
static gboolean openable(const char *uri) {
    return uri && (g_str_has_prefix(uri, "http://") || g_str_has_prefix(uri, "https://") || g_str_has_prefix(uri, "mailto:"));
}

// Links to other sites, and anything opened in a new window (the gutter
// review), go to the default browser; the window stays on cl.
static gboolean on_decide_policy(WebKitWebView *v, WebKitPolicyDecision *d, WebKitPolicyDecisionType type, gpointer _) {
    (void)v;
    if (type != WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION && type != WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION) return FALSE;
    WebKitNavigationAction *a = webkit_navigation_policy_decision_get_navigation_action(WEBKIT_NAVIGATION_POLICY_DECISION(d));
    const char *uri = webkit_uri_request_get_uri(webkit_navigation_action_get_request(a));
    if (type == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION && (same_origin(uri) || g_str_has_prefix(uri, "about:"))) return FALSE;
    if (type == WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION ? openable(uri) : webkit_navigation_action_is_user_gesture(a))
        open_outside(uri);
    webkit_policy_decision_ignore(d);
    return TRUE;
}

// window.open() doesn't ask decide-policy (only <a target=_blank> does): it
// asks for a new web view here. That's how the terminal's links open. Hand
// the URI to the browser and make no view.
static GtkWidget *on_create(WebKitWebView *v, WebKitNavigationAction *a, gpointer _) {
    (void)v;
    const char *uri = webkit_uri_request_get_uri(webkit_navigation_action_get_request(a));
    if (openable(uri)) open_outside(uri);
    return NULL;
}

// The board's mic button (voice.* in cl's config): the microphone, for cl's
// own pages only. Camera and everything else stay refused.
static gboolean on_permission(WebKitWebView *v, WebKitPermissionRequest *r, gpointer _) {
    if (WEBKIT_IS_USER_MEDIA_PERMISSION_REQUEST(r)) {
        WebKitUserMediaPermissionRequest *m = WEBKIT_USER_MEDIA_PERMISSION_REQUEST(r);
        const char *uri = webkit_web_view_get_uri(v);
        if (webkit_user_media_permission_is_for_audio_device(m) && !webkit_user_media_permission_is_for_video_device(m) &&
            uri && same_origin(uri)) {
            webkit_permission_request_allow(r);
            return TRUE;
        }
    }
    webkit_permission_request_deny(r);
    return TRUE;
}

static void on_title(WebKitWebView *v, GParamSpec *p, gpointer _) {
    (void)p;
    const char *t = webkit_web_view_get_title(v);
    gtk_window_set_title(window, t && *t ? t : "cl");
}

// Saved on close and after each page load, so a crash reopens the same page.
static void save_state(void) {
    GtkWindow *w = window;
    GKeyFile *kf = g_key_file_new();
    const char *uri = webkit_web_view_get_uri(view);
    if (uri && same_origin(uri)) g_key_file_set_string(kf, "window", "url", uri);
    int width, height;
    gtk_window_get_default_size(w, &width, &height);
    g_key_file_set_integer(kf, "window", "width", width);
    g_key_file_set_integer(kf, "window", "height", height);
    g_key_file_set_boolean(kf, "window", "maximized", gtk_window_is_maximized(w));
    g_key_file_set_double(kf, "window", "zoom", webkit_web_view_get_zoom_level(view));
    char *path = state_path();
    g_key_file_save_to_file(kf, path, NULL);
    g_free(path);
    g_key_file_unref(kf);
}

static gboolean on_close(GtkWindow *w, gpointer _) {
    (void)w;
    save_state();
    return FALSE;
}

static void on_load(WebKitWebView *v, WebKitLoadEvent e, gpointer _) {
    (void)v;
    if (e == WEBKIT_LOAD_FINISHED) save_state();
}

// ---- attention: Needs You got something new ----

#define NEEDS_EVERY_MS 4000
// Every id read so far (NULL before the first read). Only an id never seen
// before asks for attention: a flag that leaves Needs You while Claude works
// on the ticket and comes back when it stops is the same flag, not news.
static GHashTable *needs_seen;

// Asking to be activated without the user having just clicked on us: KWin
// (and Mutter) refuse to move focus and mark the window as demanding
// attention instead. GTK 4 has no urgency hint of its own; on Wayland this
// is xdg-activation, on X11 _NET_ACTIVE_WINDOW, both ending the same way.
static void want_attention(void) {
    if (gtk_window_is_active(window)) return;
    gtk_window_present(window);
}

// What the page's needs script (below) read: the ids, a line each.
static void on_needs(WebKitUserContentManager *m, JSCValue *v, gpointer _) {
    (void)m;
    if (!jsc_value_is_string(v)) return;
    char *text = jsc_value_to_string(v);
    gboolean first = !needs_seen, fresh = FALSE;
    if (first) needs_seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    char **ids = g_strsplit(text, "\n", -1);
    for (char **id = ids; *id; id++) {
        if (!**id || g_hash_table_contains(needs_seen, *id)) continue;
        g_hash_table_add(needs_seen, g_strdup(*id));
        fresh = TRUE;
    }
    g_strfreev(ids);
    g_free(text);
    // The first read is what was already there when the window opened.
    if (fresh && !first) want_attention();
}

// The page reads /api/needs itself, so the sign-in comes along, and posts
// what it read to on_needs. It runs in an isolated world (the page's own
// scripts can't get in its way) that each of cl's pages gets once, when it
// loads. Asking it from here every few seconds instead
// (webkit_web_view_call_async_javascript_function into that world) leaked
// about 170 KB in the web process per call, which is what grew it by
// gigabytes over a day (CL-186). The timeout ends a read the server never
// answers, so the next can start; not signed in or the server restarting,
// it tries again next time.
static void add_needs_script(WebKitUserContentManager *m) {
    webkit_user_content_manager_register_script_message_handler(m, "clNeeds", "cl-window");
    g_signal_connect(m, "script-message-received::clNeeds", G_CALLBACK(on_needs), NULL);
    char *url = g_strescape(start_url, NULL);
    char *js = g_strdup_printf(
        "if (location.origin === new URL(\"%s\").origin) {"
        "  let reading = false;"
        "  const read = async () => {"
        "    if (reading) return;"
        "    reading = true;"
        "    try {"
        "      const r = await fetch('/api/needs', {cache: 'no-store', signal: AbortSignal.timeout(10000)});"
        "      const j = r.ok ? await r.json() : null;"
        "      if (Array.isArray(j?.needs)) webkit.messageHandlers.clNeeds.postMessage(j.needs.join('\\n'));"
        "    } catch {}"
        "    reading = false;"
        "  };"
        "  read();"
        "  setInterval(read, %d);"
        "}",
        url, NEEDS_EVERY_MS);
    WebKitUserScript *script = webkit_user_script_new_for_world(js, WEBKIT_USER_CONTENT_INJECT_TOP_FRAME,
                                                                WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_END, "cl-window", NULL, NULL);
    webkit_user_content_manager_add_script(m, script);
    webkit_user_script_unref(script);
    g_free(js);
    g_free(url);
}

static gboolean act_reload(GtkWidget *w, GVariant *args, gpointer _) {
    (void)w, (void)args;
    webkit_web_view_reload(view);
    return TRUE;
}

static gboolean act_reload_fresh(GtkWidget *w, GVariant *args, gpointer _) {
    (void)w, (void)args;
    webkit_web_view_reload_bypass_cache(view);
    return TRUE;
}

static gboolean act_zoom(GtkWidget *w, GVariant *args, gpointer data) {
    (void)w, (void)args;
    int dir = GPOINTER_TO_INT(data);
    double z = dir == 0 ? 1.0 : webkit_web_view_get_zoom_level(view) * (dir > 0 ? 1.1 : 1 / 1.1);
    webkit_web_view_set_zoom_level(view, CLAMP(z, 0.3, 4.0));
    return TRUE;
}

static gboolean act_inspect(GtkWidget *w, GVariant *args, gpointer _) {
    (void)w, (void)args;
    webkit_web_inspector_show(webkit_web_view_get_inspector(view));
    return TRUE;
}

static void add_key(GtkShortcutController *c, const char *accel, GtkShortcutFunc f, int data) {
    gtk_shortcut_controller_add_shortcut(c, gtk_shortcut_new(gtk_shortcut_trigger_parse_string(accel),
                                                             gtk_callback_action_new(f, GINT_TO_POINTER(data), NULL)));
}

static void activate(GtkApplication *app, gpointer _) {
    if (window) {
        gtk_window_present(window);
        return;
    }
    GKeyFile *kf = g_key_file_new();
    char *path = state_path();
    gboolean have_state = g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, NULL);
    g_free(path);

    char *cookies = g_build_filename(data_dir, "cookies.sqlite", NULL);
    char *cache = g_build_filename(data_dir, "cache", NULL);
    WebKitNetworkSession *session = webkit_network_session_new(data_dir, cache);
    webkit_cookie_manager_set_persistent_storage(webkit_network_session_get_cookie_manager(session), cookies,
                                                 WEBKIT_COOKIE_PERSISTENT_STORAGE_SQLITE);
    g_free(cookies);
    g_free(cache);

    // Autoplay: the operator's spoken answer plays when it arrives, seconds
    // after the key or click that asked for it.
    WebKitWebsitePolicies *policies = webkit_website_policies_new_with_policies("autoplay", WEBKIT_AUTOPLAY_ALLOW, NULL);
    view = WEBKIT_WEB_VIEW(g_object_new(WEBKIT_TYPE_WEB_VIEW, "network-session", session, "website-policies", policies, NULL));
    g_object_unref(policies);
    WebKitSettings *s = webkit_web_view_get_settings(view);
    webkit_settings_set_javascript_can_access_clipboard(s, TRUE);
    webkit_settings_set_enable_developer_extras(s, TRUE);
    webkit_settings_set_enable_media_stream(s, TRUE);
    g_signal_connect(view, "permission-request", G_CALLBACK(on_permission), NULL);
    g_signal_connect(view, "decide-policy", G_CALLBACK(on_decide_policy), NULL);
    g_signal_connect(view, "create", G_CALLBACK(on_create), NULL);
    g_signal_connect(view, "notify::title", G_CALLBACK(on_title), NULL);
    g_signal_connect(view, "load-changed", G_CALLBACK(on_load), NULL);
    add_needs_script(webkit_web_view_get_user_content_manager(view));

    window = GTK_WINDOW(gtk_application_window_new(app));
    gtk_window_set_title(window, "cl");
    gtk_window_set_icon_name(window, APP_ID);
    gtk_window_set_child(window, GTK_WIDGET(view));
    int width = have_state ? g_key_file_get_integer(kf, "window", "width", NULL) : 0;
    int height = have_state ? g_key_file_get_integer(kf, "window", "height", NULL) : 0;
    gtk_window_set_default_size(window, width > 200 ? width : 1280, height > 150 ? height : 820);
    if (have_state && g_key_file_get_boolean(kf, "window", "maximized", NULL)) gtk_window_maximize(window);
    double zoom = have_state ? g_key_file_get_double(kf, "window", "zoom", NULL) : 0;
    if (zoom > 0) webkit_web_view_set_zoom_level(view, zoom);
    g_signal_connect(window, "close-request", G_CALLBACK(on_close), NULL);

    // Capture phase: these run before the page sees the key. Everything else
    // goes to the page.
    GtkEventController *keys = gtk_shortcut_controller_new();
    gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
    GtkShortcutController *kc = GTK_SHORTCUT_CONTROLLER(keys);
    add_key(kc, "<Control><Shift>r", act_reload, 0);
    add_key(kc, "F5", act_reload, 0);
    add_key(kc, "<Control>F5", act_reload_fresh, 0);
    add_key(kc, "<Shift>F5", act_reload_fresh, 0);
    add_key(kc, "<Control><Shift>plus", act_zoom, 1);
    add_key(kc, "<Control><Shift>equal", act_zoom, 1);
    add_key(kc, "<Control><Shift>underscore", act_zoom, -1);
    add_key(kc, "<Control><Shift>minus", act_zoom, -1);
    add_key(kc, "<Control><Shift>parenright", act_zoom, 0);
    add_key(kc, "<Control><Shift>0", act_zoom, 0);
    add_key(kc, "<Control><Shift>i", act_inspect, 0);
    gtk_widget_add_controller(GTK_WIDGET(window), keys);

    // Reopen the last page, if it was on this server.
    char *last = have_state ? g_key_file_get_string(kf, "window", "url", NULL) : NULL;
    webkit_web_view_load_uri(view, last && same_origin(last) ? last : start_url);
    g_free(last);
    g_key_file_unref(kf);

    gtk_window_present(window);
    gtk_widget_grab_focus(GTK_WIDGET(view));
}

int main(int argc, char **argv) {
    if (argc != 3) {
        g_printerr("usage: cl-window <url> <data dir> (run `cl window` instead)\n");
        return 2;
    }
    start_url = argv[1];
    data_dir = argv[2];
    origin = origin_of(start_url);
    g_mkdir_with_parents(data_dir, 0700);
    g_set_prgname(APP_ID);
    g_set_application_name("cl");
    gtk_window_set_default_icon_name(APP_ID);
    GtkApplication *app = gtk_application_new(APP_ID, G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
    // The arguments are ours, not GApplication's.
    int status = g_application_run(G_APPLICATION(app), 1, argv);
    g_object_unref(app);
    return status;
}
