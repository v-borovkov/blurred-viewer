#include "blurred_theme.h"
#include <string.h>

static void set_hex_and_rgba(char **hex_out, GdkRGBA *rgba_out, const char *hex_str, const char *fallback)
{
    const char *chosen = (hex_str && *hex_str) ? hex_str : fallback;
    g_free(*hex_out);
    *hex_out = g_strdup(chosen);
    if (!gdk_rgba_parse(rgba_out, chosen))
    {
        gdk_rgba_parse(rgba_out, fallback);
    }
}

void blurred_theme_init_defaults(BlurredTheme *theme)
{
    if (!theme)
        return;
    memset(theme, 0, sizeof(*theme));
    theme->is_light = FALSE;
    theme->blur_enabled = TRUE;
    theme->glass_opacity = 0.48;
    theme->shadow_enabled = TRUE;
    theme->shadow_intensity = 1.0;
    set_hex_and_rgba(&theme->accent_start_hex, &theme->accent_start, "#FFB857", "#FFB857");
    set_hex_and_rgba(&theme->accent_mid_hex, &theme->accent_mid, "#FF6B00", "#FF6B00");
    set_hex_and_rgba(&theme->accent_end_hex, &theme->accent_end, "#D14000", "#D14000");
    theme->squircle_rx_ratio = 0.41;
    theme->squircle_ry = 88.0;
    theme->squircle_n = 3.8;
}

void blurred_theme_clear(BlurredTheme *theme)
{
    if (!theme)
        return;
    g_clear_pointer(&theme->accent_start_hex, g_free);
    g_clear_pointer(&theme->accent_mid_hex, g_free);
    g_clear_pointer(&theme->accent_end_hex, g_free);
}

static char *get_theme_ini_path(void)
{
    return g_build_filename(g_get_user_config_dir(), "blurred", "theme.ini", NULL);
}

void blurred_theme_load(BlurredTheme *theme)
{
    if (!theme)
        return;

    blurred_theme_clear(theme);
    blurred_theme_init_defaults(theme);

    char *path = get_theme_ini_path();
    GKeyFile *kf = g_key_file_new();
    if (g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, NULL))
    {
        if (g_key_file_has_key(kf, "Appearance", "mode", NULL))
        {
            char *mode = g_key_file_get_string(kf, "Appearance", "mode", NULL);
            theme->is_light = (g_strcmp0(mode, "light") == 0);
            g_free(mode);
        }
        if (g_key_file_has_key(kf, "Appearance", "blur_enabled", NULL))
            theme->blur_enabled = g_key_file_get_boolean(kf, "Appearance", "blur_enabled", NULL);
        if (g_key_file_has_key(kf, "Appearance", "glass_opacity", NULL))
            theme->glass_opacity = CLAMP(g_key_file_get_double(kf, "Appearance", "glass_opacity", NULL), 0.20, 0.98);
        if (g_key_file_has_key(kf, "Appearance", "shadow_enabled", NULL))
            theme->shadow_enabled = g_key_file_get_boolean(kf, "Appearance", "shadow_enabled", NULL);
        if (g_key_file_has_key(kf, "Appearance", "shadow_intensity", NULL))
            theme->shadow_intensity = CLAMP(g_key_file_get_double(kf, "Appearance", "shadow_intensity", NULL), 0.0, 2.0);

        char *s = g_key_file_get_string(kf, "Appearance", "accent_start", NULL);
        char *m = g_key_file_get_string(kf, "Appearance", "accent_mid", NULL);
        char *e = g_key_file_get_string(kf, "Appearance", "accent_end", NULL);
        if (s)
            set_hex_and_rgba(&theme->accent_start_hex, &theme->accent_start, s, "#FFB857");
        if (m)
            set_hex_and_rgba(&theme->accent_mid_hex, &theme->accent_mid, m, "#FF6B00");
        if (e)
            set_hex_and_rgba(&theme->accent_end_hex, &theme->accent_end, e, "#D14000");
        g_free(s);
        g_free(m);
        g_free(e);

        if (g_key_file_has_key(kf, "Geometry", "rx_ratio", NULL))
            theme->squircle_rx_ratio = CLAMP(g_key_file_get_double(kf, "Geometry", "rx_ratio", NULL), 0.05, 0.50);
        if (g_key_file_has_key(kf, "Geometry", "ry", NULL))
            theme->squircle_ry = CLAMP(g_key_file_get_double(kf, "Geometry", "ry", NULL), 12.0, 180.0);
        if (g_key_file_has_key(kf, "Geometry", "exponent_n", NULL))
            theme->squircle_n = CLAMP(g_key_file_get_double(kf, "Geometry", "exponent_n", NULL), 2.0, 8.0);
    }

    g_key_file_free(kf);
    g_free(path);
}

void blurred_theme_apply_css(const BlurredTheme *theme, GtkWidget *window, GtkCssProvider *dynamic_provider)
{
    if (!theme)
        return;

    if (window)
    {
        if (theme->is_light)
            gtk_widget_add_css_class(window, "theme-light");
        else
            gtk_widget_remove_css_class(window, "theme-light");
    }

    if (dynamic_provider)
    {
        char *css = g_strdup_printf(
            "@define-color accent_start %s;\n"
            "@define-color accent_mid %s;\n"
            "@define-color accent_end %s;\n",
            theme->accent_start_hex ? theme->accent_start_hex : "#FFB857",
            theme->accent_mid_hex ? theme->accent_mid_hex : "#FF6B00",
            theme->accent_end_hex ? theme->accent_end_hex : "#D14000");
        gtk_css_provider_load_from_string(dynamic_provider, css);
        g_free(css);
    }
}

typedef struct
{
    BlurredTheme *theme;
    BlurredThemeChangedCb callback;
    gpointer user_data;
} ThemeWatchCtx;

static void on_theme_watch_ctx_free(gpointer data, GClosure *closure)
{
    (void)closure;
    g_free(data);
}

static gboolean file_is_theme_ini(GFile *gf)
{
    if (!gf)
        return FALSE;
    char *base = g_file_get_basename(gf);
    gboolean match = (g_strcmp0(base, "theme.ini") == 0);
    g_free(base);
    return match;
}

static void on_theme_dir_changed(GFileMonitor *monitor,
                                 GFile *file,
                                 GFile *other_file,
                                 GFileMonitorEvent event_type,
                                 gpointer user_data)
{
    (void)monitor;
    (void)event_type;
    ThemeWatchCtx *ctx = (ThemeWatchCtx *)user_data;
    if (!ctx || !ctx->theme)
        return;

    /* Reload on any event touching theme.ini (including atomic temp-file rename) */
    if (file != NULL && !file_is_theme_ini(file) && !file_is_theme_ini(other_file))
        return;

    blurred_theme_load(ctx->theme);
    if (ctx->callback)
    {
        ctx->callback(ctx->theme, ctx->user_data);
    }
}

GFileMonitor *blurred_theme_watch(BlurredTheme *theme,
                                  BlurredThemeChangedCb callback,
                                  gpointer user_data)
{
    if (!theme)
        return NULL;

    char *dir_path = g_build_filename(g_get_user_config_dir(), "blurred", NULL);
    g_mkdir_with_parents(dir_path, 0755);

    GFile *dir_file = g_file_new_for_path(dir_path);
    GFileMonitor *mon = g_file_monitor_directory(dir_file, G_FILE_MONITOR_WATCH_MOVES, NULL, NULL);
    g_object_unref(dir_file);
    g_free(dir_path);

    if (mon)
    {
        ThemeWatchCtx *ctx = g_new0(ThemeWatchCtx, 1);
        ctx->theme = theme;
        ctx->callback = callback;
        ctx->user_data = user_data;
        g_signal_connect_data(mon, "changed",
                              G_CALLBACK(on_theme_dir_changed),
                              ctx,
                              on_theme_watch_ctx_free,
                              0);
    }

    return mon;
}