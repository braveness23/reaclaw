/* dockspike-webhost: a WebKitGTK view inside a GtkPlug.
 *
 * argv[1] = X window id to embed into. Prints "XID <plug window id>" on stdout
 * so the extension can position it. Exits when stdin closes (REAPER gone).
 *
 * Also accepts theme updates over stdin, one per line:
 *   THEME --rc-bg:#112233;--rc-text:#eeeeee;...\n   (CSS custom properties)
 *   THEMEFILE /path/to/Theme.ReaperTheme\n           (shown for verification)
 * so the panel can pick up REAPER's live color theme without a restart. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <gtk/gtk.h>
#include <gtk/gtkx.h>
#include <webkit2/webkit2.h>

static const char* kPage =
        "<!doctype html><html><head><meta charset=utf-8><style>"
        "html,body{margin:0;height:100%;font:14px/1.45 sans-serif;"
        "background:var(--rc-bg,#1d2533);color:var(--rc-text,#e6e9ef)}"
        "body{display:flex;flex-direction:column}"
        "header{padding:8px 12px;background:var(--rc-bg2,#2b3a55);"
        "display:flex;justify-content:space-between}"
        "#themeinfo{padding:2px 12px;font-size:11px;opacity:.65;"
        "background:var(--rc-bg2,#2b3a55);color:var(--rc-dim,#b7c0d1)}"
        "#log{flex:1;overflow:auto;padding:12px}"
        ".m{max-width:80%;padding:8px 10px;border-radius:8px;margin:0 0 10px}"
        ".u{background:var(--rc-accent,#3b5b8c);margin-left:auto}"
        ".a{background:var(--rc-bg2,#2a3242);border:1px solid var(--rc-border,transparent)}"
        "code,pre{font-family:monospace;background:var(--rc-input-bg,#0f141d);border-radius:4px}"
        "pre{padding:8px;white-space:pre-wrap}"
        "footer{display:flex;gap:6px;padding:8px;background:var(--rc-bg2,#2b3a55)}"
        "input{flex:1;padding:6px;border:0;border-radius:4px;"
        "background:var(--rc-input-bg,#fff);color:var(--rc-text,#000)}"
        "</style></head><body>"
        "<header><b>ReaClaw Chat &middot; dock test</b><span id=info></span></header>"
        "<div id=themeinfo>theme: (none pushed yet)</div>"
        "<div id=log>"
        "<div class='m u'>make the kick louder</div>"
        "<div class='m a'>Raised <b>Kick</b> by <code>+3 dB</code> (now -4.2 dB). Undo?"
        "<pre>POST /state/tracks/0 {\"volume_db\": -4.2}</pre></div>"
        "</div>"
        "<footer><input id=inp placeholder='Type a message'><button>Send</button></footer>"
        "<script>"
        "function tick(){document.getElementById('info').textContent="
        "innerWidth+'\\u00d7'+innerHeight+' px \\u00b7 '+new Date().toLocaleTimeString()}"
        "tick();setInterval(tick,500);addEventListener('resize',tick);"
        "document.querySelector('button').onclick=function(){var i=document.getElementById('inp');"
        "if(!i.value)return;var d=document.createElement('div');d.className='m u';"
        "d.textContent=i.value;document.getElementById('log').appendChild(d);i.value=''};"
        "</script></body></html>";

static WebKitWebView* g_view;
static gboolean g_loaded = FALSE;
static gchar* g_theme_css = NULL;  /* last THEME payload, applied once loaded */
static gchar* g_theme_file = NULL; /* last THEMEFILE payload */

static void apply_theme(void) {
    if (!g_view || !g_loaded)
        return;
    GString* js = g_string_new(NULL);
    if (g_theme_css && *g_theme_css)
        g_string_append_printf(
                js, "document.documentElement.style.cssText += \"%s\";", g_theme_css);
    if (g_theme_file) {
        gchar* esc = g_strescape(g_theme_file, NULL);
        g_string_append_printf(js,
                               "var e=document.getElementById('themeinfo');"
                               "if(e)e.textContent='theme: %s';",
                               esc);
        g_free(esc);
    }
    if (js->len)
        webkit_web_view_evaluate_javascript(g_view, js->str, -1, NULL, NULL, NULL, NULL, NULL);
    g_string_free(js, TRUE);
}

static void on_load_changed(WebKitWebView* view, WebKitLoadEvent event, gpointer data) {
    (void)view;
    (void)data;
    if (event == WEBKIT_LOAD_FINISHED) {
        g_loaded = TRUE;
        apply_theme();
    }
}

static void handle_line(const char* line) {
    if (strncmp(line, "THEME ", 6) == 0) {
        g_free(g_theme_css);
        g_theme_css = g_strdup(line + 6);
        apply_theme();
    } else if (strncmp(line, "THEMEFILE ", 10) == 0) {
        g_free(g_theme_file);
        g_theme_file = g_strdup(line + 10);
        apply_theme();
    }
}

static GString* g_rx;

static gboolean on_stdin(GIOChannel* ch, GIOCondition cond, gpointer data) {
    (void)data;
    gchar buf[512];
    gsize n = 0;
    if (cond & (G_IO_HUP | G_IO_ERR) ||
        g_io_channel_read_chars(ch, buf, sizeof(buf), &n, NULL) != G_IO_STATUS_NORMAL || n == 0) {
        gtk_main_quit();
        return FALSE;
    }
    g_string_append_len(g_rx, buf, (gssize)n);
    char* nl;
    while ((nl = memchr(g_rx->str, '\n', g_rx->len)) != NULL) {
        gsize linelen = (gsize)(nl - g_rx->str);
        gchar* line = g_strndup(g_rx->str, linelen);
        handle_line(line);
        g_free(line);
        g_string_erase(g_rx, 0, (gssize)(linelen + 1));
    }
    return TRUE;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s <parent-xid>\n", argv[0]);
        return 2;
    }
    Window parent = (Window)strtoul(argv[1], NULL, 10);
    gdk_set_allowed_backends("x11");
    gtk_init(&argc, &argv);

    GtkWidget* plug = gtk_plug_new(parent);
    GtkWidget* view = webkit_web_view_new();
    g_view = WEBKIT_WEB_VIEW(view);
    g_signal_connect(view, "load-changed", G_CALLBACK(on_load_changed), NULL);
    gtk_container_add(GTK_CONTAINER(plug), view);
    webkit_web_view_load_html(g_view, kPage, NULL);
    gtk_widget_show_all(plug);

    printf("XID %lu\n", (unsigned long)gtk_plug_get_id(GTK_PLUG(plug)));
    fflush(stdout);

    g_rx = g_string_new(NULL);
    GIOChannel* in = g_io_channel_unix_new(0);
    g_io_add_watch(in, G_IO_IN | G_IO_HUP | G_IO_ERR, on_stdin, NULL);
    g_signal_connect(plug, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    gtk_main();
    return 0;
}
