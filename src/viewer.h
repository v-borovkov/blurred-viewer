#ifndef VIEWER_H
#define VIEWER_H

#include <gtk/gtk.h>
#include <gio/gio.h>
#include "blurred_theme.h"

#ifndef DATADIR
#define DATADIR "/usr/local/share/blurred_viewer"
#endif

typedef struct
{
    GtkWidget *window;
    GtkWidget *bg_canvas;
    GtkWidget *canvas;
    GtkWidget *title_label;
    GtkWidget *info_label;
    GtkWidget *zoom_label;
    GtkWidget *fit_btn;
    GtkWidget *prev_btn;
    GtkWidget *next_btn;

    /* Live Theme & Superellipse State */
    BlurredTheme theme;
    GtkCssProvider *dynamic_css;
    GFileMonitor *theme_monitor;

    /* Current Image & Directory Playlist */
    GdkTexture *texture;
    char *current_file;
    char *current_dir;
    GPtrArray *image_paths;
    int current_index;

    /* Viewport Transform State */
    gboolean fit_to_window;
    double zoom;
    double pan_x;
    double pan_y;

    /* Panning, Hover & Drag-and-Drop Tracking */
    gboolean is_panning;
    gboolean is_drop_hover;
    double pan_start_x;
    double pan_start_y;
    double pointer_x;
    double pointer_y;
    gboolean has_pointer;
} ViewerState;

/* viewer_squircle.c */
void viewer_build_squircle_path(cairo_t *cr, double x, double y, double w, double h, double rx, double ry, double n);
void on_draw_viewer_squircle(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer data);

/* viewer_files.c */
gboolean is_supported_image_file(const char *path);
void load_image_and_directory(ViewerState *state, const char *path);
void viewer_step_image(ViewerState *state, int delta);
void viewer_open_file_dialog(ViewerState *state);

/* viewer_canvas.c */
double viewer_compute_fit_scale(ViewerState *state, int view_w, int view_h);
void viewer_clamp_pan(ViewerState *state, int view_w, int view_h);
void viewer_set_zoom_at_point(ViewerState *state, double new_zoom, double anchor_x, double anchor_y);
void viewer_reset_to_fit(ViewerState *state);
void viewer_set_actual_size(ViewerState *state);
void on_draw_image_canvas(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer data);

/* viewer_ui.c */
void update_viewer_header_info(ViewerState *state);
void activate_viewer_with_path(GtkApplication *app, const char *initial_path);
void activate_viewer(GtkApplication *app, gpointer user_data);

#endif /* VIEWER_H */