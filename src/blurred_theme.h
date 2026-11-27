#ifndef BLURRED_THEME_H
#define BLURRED_THEME_H

#include <gtk/gtk.h>
#include <gio/gio.h>

typedef struct
{
    gboolean is_light;
    gboolean blur_enabled;
    double glass_opacity;
    gboolean shadow_enabled;
    double shadow_intensity;

    GdkRGBA accent_start;
    GdkRGBA accent_mid;
    GdkRGBA accent_end;

    char *accent_start_hex;
    char *accent_mid_hex;
    char *accent_end_hex;

    double squircle_rx_ratio;
    double squircle_ry;
    double squircle_n;
} BlurredTheme;

typedef void (*BlurredThemeChangedCb)(const BlurredTheme *theme, gpointer user_data);

void blurred_theme_init_defaults(BlurredTheme *theme);
void blurred_theme_clear(BlurredTheme *theme);
void blurred_theme_load(BlurredTheme *theme);
void blurred_theme_apply_css(const BlurredTheme *theme, GtkWidget *window, GtkCssProvider *dynamic_provider);

GFileMonitor *blurred_theme_watch(BlurredTheme *theme,
                                  BlurredThemeChangedCb callback,
                                  gpointer user_data);

#endif /* BLURRED_THEME_H */