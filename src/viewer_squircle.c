#include "viewer.h"
#include <math.h>

void viewer_build_squircle_path(cairo_t *cr, double x, double y, double w, double h, double rx, double ry, double n)
{
    if (rx > w / 2.0)
        rx = w / 2.0;
    if (ry > h / 2.0)
        ry = h / 2.0;

    const int steps = 240;
    const double exp_val = 2.0 / n;

    double cx_tr = x + w - rx, cy_tr = y + ry;
    double cx_br = x + w - rx, cy_br = y + h - ry;
    double cx_bl = x + rx, cy_bl = y + h - ry;
    double cx_tl = x + rx, cy_tl = y + ry;

    cairo_new_sub_path(cr);

    for (int i = 0; i <= steps; i++)
    {
        double t = -G_PI_2 + (G_PI_2 * i) / steps;
        double cos_t = cos(t), sin_t = sin(t);
        double px = cx_tr + rx * copysign(pow(fabs(cos_t), exp_val), cos_t);
        double py = cy_tr + ry * copysign(pow(fabs(sin_t), exp_val), sin_t);
        if (i == 0)
            cairo_move_to(cr, px, py);
        else
            cairo_line_to(cr, px, py);
    }

    for (int i = 0; i <= steps; i++)
    {
        double t = (G_PI_2 * i) / steps;
        double cos_t = cos(t), sin_t = sin(t);
        double px = cx_br + rx * copysign(pow(fabs(cos_t), exp_val), cos_t);
        double py = cy_br + ry * copysign(pow(fabs(sin_t), exp_val), sin_t);
        cairo_line_to(cr, px, py);
    }

    for (int i = 0; i <= steps; i++)
    {
        double t = G_PI_2 + (G_PI_2 * i) / steps;
        double cos_t = cos(t), sin_t = sin(t);
        double px = cx_bl + rx * copysign(pow(fabs(cos_t), exp_val), cos_t);
        double py = cy_bl + ry * copysign(pow(fabs(sin_t), exp_val), sin_t);
        cairo_line_to(cr, px, py);
    }

    for (int i = 0; i <= steps; i++)
    {
        double t = G_PI + (G_PI_2 * i) / steps;
        double cos_t = cos(t), sin_t = sin(t);
        double px = cx_tl + rx * copysign(pow(fabs(cos_t), exp_val), cos_t);
        double py = cy_tl + ry * copysign(pow(fabs(sin_t), exp_val), sin_t);
        cairo_line_to(cr, px, py);
    }

    cairo_close_path(cr);
}

static void cairo_concave_header_path(cairo_t *cr, double x, double y, double w, double h_center, double dip)
{
    double y_bottom = y + h_center;
    double y_tip = y + h_center + dip;
    double curve_w = 46.0;

    cairo_new_sub_path(cr);
    cairo_move_to(cr, x, y);
    cairo_line_to(cr, x + w, y);
    cairo_line_to(cr, x + w, y_tip);

    cairo_curve_to(cr,
                   x + w, y_bottom,
                   x + w - curve_w * 0.45, y_bottom,
                   x + w - curve_w, y_bottom);

    cairo_line_to(cr, x + curve_w, y_bottom);

    cairo_curve_to(cr,
                   x + curve_w * 0.45, y_bottom,
                   x, y_bottom,
                   x, y_tip);

    cairo_close_path(cr);
}

void on_draw_viewer_squircle(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer data)
{
    ViewerState *state = (ViewerState *)data;
    if (width <= 0 || height <= 0)
        return;

    GtkWidget *toplevel = gtk_widget_get_ancestor(GTK_WIDGET(area), GTK_TYPE_WINDOW);
    gboolean is_full = (toplevel && GTK_IS_WINDOW(toplevel))
                           ? (gtk_window_is_maximized(GTK_WINDOW(toplevel)) ||
                              gtk_window_is_fullscreen(GTK_WINDOW(toplevel)))
                           : FALSE;

    const BlurredTheme *theme = state ? &state->theme : NULL;
    gboolean light = theme ? theme->is_light : FALSE;
    double alpha = (theme && !theme->blur_enabled) ? 0.94 : (theme ? theme->glass_opacity : 0.48);

    double pad = is_full ? 0.0 : 14.0;
    double x = pad;
    double y = pad;
    double w = (double)width - pad * 2.0;
    double h = (double)height - pad * 2.0;
    if (w <= 0 || h <= 0)
        return;

    double n_outer = theme ? theme->squircle_n : 3.8;
    double rx_outer = is_full ? 0.0 : (w * (theme ? theme->squircle_rx_ratio : 0.41));
    double ry_outer = is_full ? 0.0 : (theme ? theme->squircle_ry : 88.0);

    GdkRGBA c0 = theme ? theme->accent_start : (GdkRGBA){1.0, 0.72, 0.34, 0.92};
    GdkRGBA c1 = theme ? theme->accent_mid : (GdkRGBA){1.0, 0.42, 0.00, 0.95};
    GdkRGBA c2 = theme ? theme->accent_end : (GdkRGBA){0.82, 0.25, 0.00, 0.90};

    cairo_set_antialias(cr, CAIRO_ANTIALIAS_BEST);

    cairo_save(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_restore(cr);

    /* 0. Custom Superellipse Window Drop Shadow (live from blurred-settings) */
    gboolean sh_on = theme ? theme->shadow_enabled : TRUE;
    double sh_mult = theme ? theme->shadow_intensity : 1.0;
    if (!is_full && sh_on && sh_mult > 0.01)
    {
        for (int i = 14; i >= 1; i--)
        {
            double spread = (double)i * 0.95;
            double y_off = (double)i * 0.35;
            double a = (0.008 + (14.0 - i) * 0.0022) * sh_mult;

            cairo_save(cr);
            viewer_build_squircle_path(cr,
                                       x - spread,
                                       y - spread + y_off,
                                       w + spread * 2.0,
                                       h + spread * 2.0,
                                       rx_outer + spread,
                                       ry_outer + spread,
                                       n_outer);
            cairo_set_source_rgba(cr, 10.0 / 255.0, 14.0 / 255.0, 22.0 / 255.0, a);
            cairo_fill(cr);
            cairo_restore(cr);
        }
    }

    /* Clip everything inside the outer superellipse */
    cairo_save(cr);
    viewer_build_squircle_path(cr, x + 1.2, y + 1.2, w - 2.4, h - 2.4, rx_outer, ry_outer, n_outer);
    cairo_clip(cr);

    /* 1. Translucent Glass Body (Dark Slate or Frosted Alabaster) */
    cairo_pattern_t *bg_grad = cairo_pattern_create_linear(x, y, x + w, y + h);
    if (light)
    {
        cairo_pattern_add_color_stop_rgba(bg_grad, 0.00, 0.95, 0.96, 0.98, MIN(0.96, alpha + 0.24));
        cairo_pattern_add_color_stop_rgba(bg_grad, 0.50, 0.90, 0.92, 0.96, MIN(0.96, alpha + 0.22));
        cairo_pattern_add_color_stop_rgba(bg_grad, 1.00, 0.85, 0.88, 0.93, MIN(0.96, alpha + 0.26));
    }
    else
    {
        cairo_pattern_add_color_stop_rgba(bg_grad, 0.00, 34.0 / 255.0, 38.0 / 255.0, 50.0 / 255.0, alpha);
        cairo_pattern_add_color_stop_rgba(bg_grad, 0.50, 22.0 / 255.0, 25.0 / 255.0, 34.0 / 255.0, alpha);
        cairo_pattern_add_color_stop_rgba(bg_grad, 1.00, 14.0 / 255.0, 17.0 / 255.0, 24.0 / 255.0, MIN(0.98, alpha + 0.04));
    }
    cairo_set_source(cr, bg_grad);
    cairo_paint(cr);
    cairo_pattern_destroy(bg_grad);

    /* 2. Frosted Translucent Concave-Bottom Header Bar */
    double hdr_center_h = 66.0;
    double hdr_ear_dip = 24.0;

    for (int i = 16; i >= 1; i--)
    {
        cairo_save(cr);
        cairo_concave_header_path(cr, x, y + i * 1.25, w, hdr_center_h, hdr_ear_dip);
        double a = 0.012 + (16.0 - i) * 0.0026;
        cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, light ? (a * 0.45) : a);
        cairo_fill(cr);
        cairo_restore(cr);
    }

    cairo_pattern_t *frosted_hdr_grad = cairo_pattern_create_linear(x, y, x, y + hdr_center_h + hdr_ear_dip);
    if (light)
    {
        cairo_pattern_add_color_stop_rgba(frosted_hdr_grad, 0.00, 0.99, 0.99, 1.00, 0.88);
        cairo_pattern_add_color_stop_rgba(frosted_hdr_grad, 0.50, 0.94, 0.96, 0.98, 0.84);
        cairo_pattern_add_color_stop_rgba(frosted_hdr_grad, 1.00, 0.88, 0.90, 0.95, 0.80);
    }
    else
    {
        cairo_pattern_add_color_stop_rgba(frosted_hdr_grad, 0.00, 86.0 / 255.0, 94.0 / 255.0, 112.0 / 255.0, 0.76);
        cairo_pattern_add_color_stop_rgba(frosted_hdr_grad, 0.45, 70.0 / 255.0, 77.0 / 255.0, 93.0 / 255.0, 0.72);
        cairo_pattern_add_color_stop_rgba(frosted_hdr_grad, 0.90, 56.0 / 255.0, 62.0 / 255.0, 76.0 / 255.0, 0.68);
        cairo_pattern_add_color_stop_rgba(frosted_hdr_grad, 1.00, 48.0 / 255.0, 53.0 / 255.0, 66.0 / 255.0, 0.66);
    }

    cairo_concave_header_path(cr, x, y, w, hdr_center_h, hdr_ear_dip);
    cairo_set_source(cr, frosted_hdr_grad);
    cairo_fill_preserve(cr);
    cairo_pattern_destroy(frosted_hdr_grad);

    cairo_set_source_rgba(cr, light ? 0.55 : 0.65, light ? 0.60 : 0.70, light ? 0.70 : 0.80, 0.45);
    cairo_set_line_width(cr, 1.3);
    cairo_stroke(cr);

    cairo_save(cr);
    cairo_concave_header_path(cr, x, y, w, hdr_center_h, hdr_ear_dip);
    cairo_clip(cr);
    viewer_build_squircle_path(cr, x + 1.2, y + 1.2, w - 2.4, h - 2.4, rx_outer, ry_outer, n_outer);
    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, light ? 0.75 : 0.34);
    cairo_set_line_width(cr, 1.6);
    cairo_stroke(cr);
    cairo_restore(cr);

    if (!is_full)
    {
        viewer_build_squircle_path(cr, x + 1.2, y + 1.2, w - 2.4, h - 2.4, rx_outer, ry_outer, n_outer);
        cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, light ? 0.65 : 0.24);
        cairo_set_line_width(cr, 1.4);
        cairo_stroke(cr);
    }

    cairo_restore(cr);

    /* 3. 2px Dynamic Accent Gradient Border around Outer Superellipse Silhouette */
    if (!is_full)
    {
        cairo_save(cr);
        viewer_build_squircle_path(cr, x + 1.0, y + 1.0, w - 2.0, h - 2.0, rx_outer, ry_outer, n_outer);

        cairo_pattern_t *rim_grad = cairo_pattern_create_linear(x, y, x + w, y + h);
        cairo_pattern_add_color_stop_rgba(rim_grad, 0.0, c0.red, c0.green, c0.blue, 0.92);
        cairo_pattern_add_color_stop_rgba(rim_grad, 0.5, c1.red, c1.green, c1.blue, 0.95);
        cairo_pattern_add_color_stop_rgba(rim_grad, 1.0, c2.red, c2.green, c2.blue, 0.90);

        cairo_set_source(cr, rim_grad);
        cairo_set_line_width(cr, 2.0);
        cairo_stroke(cr);

        cairo_pattern_destroy(rim_grad);
        cairo_restore(cr);
    }
}