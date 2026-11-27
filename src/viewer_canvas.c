#include "viewer.h"
#include <math.h>

static gboolean is_window_fullscreen_or_max(GtkWidget *widget)
{
    if (!widget)
        return FALSE;
    GtkWidget *toplevel = gtk_widget_get_ancestor(widget, GTK_TYPE_WINDOW);
    if (!toplevel || !GTK_IS_WINDOW(toplevel))
        return FALSE;
    return gtk_window_is_maximized(GTK_WINDOW(toplevel)) ||
           gtk_window_is_fullscreen(GTK_WINDOW(toplevel));
}

double viewer_compute_fit_scale(ViewerState *state, int view_w, int view_h)
{
    if (!state || !state->texture || view_w <= 0 || view_h <= 0)
        return 1.0;

    double img_w = (double)gdk_texture_get_width(state->texture);
    double img_h = (double)gdk_texture_get_height(state->texture);
    if (img_w <= 0.0 || img_h <= 0.0)
        return 1.0;

    gboolean is_full = is_window_fullscreen_or_max(state->canvas);
    double pad_x = is_full ? 32.0 : 84.0;
    double pad_y = is_full ? 96.0 : 124.0;

    double avail_w = MAX(32.0, (double)view_w - pad_x);
    double avail_h = MAX(32.0, (double)view_h - pad_y);

    double scale_w = avail_w / img_w;
    double scale_h = avail_h / img_h;
    double fit = MIN(scale_w, scale_h);

    return MIN(1.0, fit);
}

void viewer_clamp_pan(ViewerState *state, int view_w, int view_h)
{
    if (!state || !state->texture || view_w <= 0 || view_h <= 0)
    {
        if (state)
        {
            state->pan_x = 0.0;
            state->pan_y = 0.0;
        }
        return;
    }

    gboolean is_full = is_window_fullscreen_or_max(state->canvas);
    double outer_pad = is_full ? 0.0 : 28.0;
    double inner_w = MAX(1.0, (double)view_w - outer_pad);
    double inner_h = MAX(1.0, (double)view_h - outer_pad);

    double scaled_w = (double)gdk_texture_get_width(state->texture) * state->zoom;
    double scaled_h = (double)gdk_texture_get_height(state->texture) * state->zoom;

    double max_pan_x = MAX(0.0, (scaled_w - inner_w) * 0.5);
    double max_pan_y = MAX(0.0, (scaled_h - inner_h) * 0.5);

    state->pan_x = CLAMP(state->pan_x, -max_pan_x, max_pan_x);
    state->pan_y = CLAMP(state->pan_y, -max_pan_y, max_pan_y);
}

void viewer_set_zoom_at_point(ViewerState *state, double new_zoom, double anchor_x, double anchor_y)
{
    if (!state || !state->texture)
        return;

    int view_w = gtk_widget_get_width(state->canvas);
    int view_h = gtk_widget_get_height(state->canvas);
    if (view_w <= 0 || view_h <= 0)
        return;

    if (state->fit_to_window)
    {
        state->zoom = viewer_compute_fit_scale(state, view_w, view_h);
    }

    double old_zoom = state->zoom;
    new_zoom = CLAMP(new_zoom, 0.05, 16.0);
    if (fabs(new_zoom - old_zoom) < 1e-5)
        return;

    state->fit_to_window = FALSE;

    double cx = (double)view_w * 0.5;
    double cy = (double)view_h * 0.5;
    double dx = anchor_x - (cx + state->pan_x);
    double dy = anchor_y - (cy + state->pan_y);
    double ratio = new_zoom / old_zoom;

    state->zoom = new_zoom;
    state->pan_x -= dx * (ratio - 1.0);
    state->pan_y -= dy * (ratio - 1.0);

    viewer_clamp_pan(state, view_w, view_h);
    update_viewer_header_info(state);
    gtk_widget_queue_draw(state->canvas);
}

void viewer_reset_to_fit(ViewerState *state)
{
    if (!state)
        return;

    state->fit_to_window = TRUE;
    state->pan_x = 0.0;
    state->pan_y = 0.0;

    int view_w = state->canvas ? gtk_widget_get_width(state->canvas) : 0;
    int view_h = state->canvas ? gtk_widget_get_height(state->canvas) : 0;
    state->zoom = viewer_compute_fit_scale(state, view_w, view_h);

    update_viewer_header_info(state);
    if (state->canvas)
    {
        gtk_widget_queue_draw(state->canvas);
    }
}

void viewer_set_actual_size(ViewerState *state)
{
    if (!state)
        return;

    state->fit_to_window = FALSE;
    state->zoom = 1.0;
    state->pan_x = 0.0;
    state->pan_y = 0.0;

    int view_w = state->canvas ? gtk_widget_get_width(state->canvas) : 0;
    int view_h = state->canvas ? gtk_widget_get_height(state->canvas) : 0;
    viewer_clamp_pan(state, view_w, view_h);

    update_viewer_header_info(state);
    if (state->canvas)
    {
        gtk_widget_queue_draw(state->canvas);
    }
}

static void apply_window_squircle_clip(GtkDrawingArea *area, cairo_t *cr, const BlurredTheme *theme)
{
    GtkWidget *widget = GTK_WIDGET(area);
    GtkWidget *toplevel = gtk_widget_get_ancestor(widget, GTK_TYPE_WINDOW);
    if (!toplevel || !GTK_IS_WINDOW(toplevel))
        return;

    if (gtk_window_is_maximized(GTK_WINDOW(toplevel)) ||
        gtk_window_is_fullscreen(GTK_WINDOW(toplevel)))
        return;

    int win_w = gtk_widget_get_width(toplevel);
    int win_h = gtk_widget_get_height(toplevel);
    if (win_w <= 0 || win_h <= 0)
        return;

    graphene_point_t win_origin = GRAPHENE_POINT_INIT(0.0f, 0.0f);
    graphene_point_t rel = GRAPHENE_POINT_INIT(0.0f, 0.0f);
    if (!gtk_widget_compute_point(toplevel, widget, &win_origin, &rel))
        return;

    double pad = 14.0;
    double x = (double)rel.x + pad;
    double y = (double)rel.y + pad;
    double w = (double)win_w - pad * 2.0;
    double h = (double)win_h - pad * 2.0;
    if (w <= 4.0 || h <= 4.0)
        return;

    double rx_outer = w * (theme ? theme->squircle_rx_ratio : 0.41);
    double ry_outer = theme ? theme->squircle_ry : 88.0;
    double n_outer = theme ? theme->squircle_n : 3.8;

    viewer_build_squircle_path(cr, x + 1.8, y + 1.8, w - 3.6, h - 3.6, rx_outer, ry_outer, n_outer);
    cairo_clip(cr);
}

static void draw_drop_highlight(cairo_t *cr, int width, int height, const BlurredTheme *theme)
{
    double pad = 28.0;
    double x = pad;
    double y = pad + 68.0;
    double w = MAX(10.0, (double)width - pad * 2.0);
    double h = MAX(10.0, (double)height - pad * 2.0 - 68.0);
    double r = 24.0;

    GdkRGBA c0 = theme ? theme->accent_start : (GdkRGBA){1.0, 0.72, 0.34, 0.90};
    GdkRGBA c1 = theme ? theme->accent_mid : (GdkRGBA){1.0, 0.42, 0.0, 0.14};

    cairo_save(cr);
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -G_PI_2, 0.0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0.0, G_PI_2);
    cairo_arc(cr, x + r, y + h - r, r, G_PI_2, G_PI);
    cairo_arc(cr, x + r, y + r, r, G_PI, 3.0 * G_PI_2);
    cairo_close_path(cr);

    cairo_set_source_rgba(cr, c1.red, c1.green, c1.blue, 0.14);
    cairo_fill_preserve(cr);

    double dashes[] = {10.0, 6.0};
    cairo_set_dash(cr, dashes, 2, 0.0);
    cairo_set_source_rgba(cr, c0.red, c0.green, c0.blue, 0.90);
    cairo_set_line_width(cr, 2.2);
    cairo_stroke(cr);
    cairo_restore(cr);
}

void on_draw_image_canvas(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer data)
{
    ViewerState *state = (ViewerState *)data;
    if (!state || width <= 0 || height <= 0)
        return;

    const BlurredTheme *theme = &state->theme;

    if (!state->texture)
    {
        if (theme->is_light)
            cairo_set_source_rgba(cr, 0.10, 0.12, 0.16, 0.72);
        else
            cairo_set_source_rgba(cr, 0.92, 0.94, 0.96, 0.72);

        cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(cr, 15.0);
        const char *msg = "Drop an image here or click Open";
        cairo_text_extents_t ext;
        cairo_text_extents(cr, msg, &ext);
        cairo_move_to(cr, (width - ext.width) * 0.5, (height + ext.height) * 0.5 + 24.0);
        cairo_show_text(cr, msg);

        if (state->is_drop_hover)
            draw_drop_highlight(cr, width, height, theme);
        return;
    }

    double fit_y_offset = 0.0;
    if (state->fit_to_window)
    {
        double fit = viewer_compute_fit_scale(state, width, height);
        if (fabs(fit - state->zoom) > 1e-4)
        {
            state->zoom = fit;
            update_viewer_header_info(state);
        }
        state->pan_x = 0.0;
        state->pan_y = 0.0;
        fit_y_offset = 33.0;
    }
    else
    {
        viewer_clamp_pan(state, width, height);
    }

    int img_w = gdk_texture_get_width(state->texture);
    int img_h = gdk_texture_get_height(state->texture);
    double draw_w = (double)img_w * state->zoom;
    double draw_h = (double)img_h * state->zoom;
    double draw_x = ((double)width - draw_w) * 0.5 + state->pan_x;
    double draw_y = ((double)height - draw_h) * 0.5 + state->pan_y + fit_y_offset;

    cairo_save(cr);
    apply_window_squircle_clip(area, cr, theme);

    GtkSnapshot *snapshot = gtk_snapshot_new();
    graphene_rect_t bounds = GRAPHENE_RECT_INIT((float)draw_x, (float)draw_y, (float)draw_w, (float)draw_h);
    GskScalingFilter filter = (state->zoom > 2.5) ? GSK_SCALING_FILTER_NEAREST : GSK_SCALING_FILTER_TRILINEAR;
    gtk_snapshot_append_scaled_texture(snapshot, state->texture, filter, &bounds);

    GskRenderNode *node = gtk_snapshot_free_to_node(snapshot);
    if (node)
    {
        gsk_render_node_draw(node, cr);
        gsk_render_node_unref(node);
    }

    cairo_restore(cr);

    if (state->is_drop_hover)
    {
        draw_drop_highlight(cr, width, height, theme);
    }
}