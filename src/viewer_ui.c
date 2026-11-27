#include "viewer.h"
#include <math.h>
#include <string.h>

/* --- 8-Way Borderless Window Edge Resize --- */
static gboolean detect_resize_edge(GtkWidget *window, double x, double y, GdkSurfaceEdge *out_edge)
{
    int w = gtk_widget_get_width(window);
    int h = gtk_widget_get_height(window);
    const double margin = 22.0;

    if (gtk_window_is_maximized(GTK_WINDOW(window)) ||
        gtk_window_is_fullscreen(GTK_WINDOW(window)))
        return FALSE;

    gboolean left = (x >= 0 && x <= margin);
    gboolean right = (x >= w - margin && x <= w);
    gboolean top = (y >= 0 && y <= margin);
    gboolean bottom = (y >= h - margin && y <= h);

    if (top && left)
    {
        *out_edge = GDK_SURFACE_EDGE_NORTH_WEST;
        return TRUE;
    }
    if (top && right)
    {
        *out_edge = GDK_SURFACE_EDGE_NORTH_EAST;
        return TRUE;
    }
    if (bottom && left)
    {
        *out_edge = GDK_SURFACE_EDGE_SOUTH_WEST;
        return TRUE;
    }
    if (bottom && right)
    {
        *out_edge = GDK_SURFACE_EDGE_SOUTH_EAST;
        return TRUE;
    }
    if (left)
    {
        *out_edge = GDK_SURFACE_EDGE_WEST;
        return TRUE;
    }
    if (right)
    {
        *out_edge = GDK_SURFACE_EDGE_EAST;
        return TRUE;
    }
    if (top)
    {
        *out_edge = GDK_SURFACE_EDGE_NORTH;
        return TRUE;
    }
    if (bottom)
    {
        *out_edge = GDK_SURFACE_EDGE_SOUTH;
        return TRUE;
    }
    return FALSE;
}

static const char *cursor_name_for_edge(GdkSurfaceEdge edge)
{
    switch (edge)
    {
    case GDK_SURFACE_EDGE_NORTH_WEST:
    case GDK_SURFACE_EDGE_SOUTH_EAST:
        return "nwse-resize";
    case GDK_SURFACE_EDGE_NORTH_EAST:
    case GDK_SURFACE_EDGE_SOUTH_WEST:
        return "nesw-resize";
    case GDK_SURFACE_EDGE_WEST:
    case GDK_SURFACE_EDGE_EAST:
        return "ew-resize";
    case GDK_SURFACE_EDGE_NORTH:
    case GDK_SURFACE_EDGE_SOUTH:
        return "ns-resize";
    default:
        return "default";
    }
}

static void on_window_border_motion(GtkEventControllerMotion *ctrl, double x, double y, gpointer user_data)
{
    (void)ctrl;
    GtkWidget *window = GTK_WIDGET(user_data);
    GdkSurfaceEdge edge;
    if (detect_resize_edge(window, x, y, &edge))
        gtk_widget_set_cursor_from_name(window, cursor_name_for_edge(edge));
    else
        gtk_widget_set_cursor_from_name(window, NULL);
}

static void on_window_border_pressed(GtkGestureClick *gesture, int n_press, double x, double y, gpointer user_data)
{
    (void)n_press;
    GtkWidget *window = GTK_WIDGET(user_data);
    GdkSurfaceEdge edge;
    if (detect_resize_edge(window, x, y, &edge))
    {
        GtkNative *native = gtk_widget_get_native(window);
        GdkSurface *surface = gtk_native_get_surface(native);
        GdkEvent *event = gtk_gesture_get_last_event(GTK_GESTURE(gesture), NULL);
        if (GDK_IS_TOPLEVEL(surface) && event != NULL)
        {
            gdk_toplevel_begin_resize(GDK_TOPLEVEL(surface), edge,
                                      gdk_event_get_device(event), GDK_BUTTON_PRIMARY,
                                      x, y, gdk_event_get_time(event));
            gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
        }
    }
}

/* --- Drag-and-Drop File & Folder Opening --- */
static gboolean try_load_dropped_gfile(ViewerState *state, GFile *gf)
{
    if (!state || !G_IS_FILE(gf))
        return FALSE;

    char *path = g_file_get_path(gf);
    if (!path)
    {
        char *uri = g_file_get_uri(gf);
        if (uri)
        {
            path = g_filename_from_uri(uri, NULL, NULL);
            g_free(uri);
        }
    }

    gboolean loaded = FALSE;
    if (path && (is_supported_image_file(path) || g_file_test(path, G_FILE_TEST_IS_DIR)))
    {
        load_image_and_directory(state, path);
        loaded = TRUE;
    }
    g_free(path);
    return loaded;
}

static GdkDragAction on_drop_enter(GtkDropTarget *target, double x, double y, gpointer user_data)
{
    (void)target;
    (void)x;
    (void)y;
    ViewerState *state = (ViewerState *)user_data;
    state->is_drop_hover = TRUE;
    if (state->canvas)
        gtk_widget_queue_draw(state->canvas);
    return GDK_ACTION_COPY;
}

static void on_drop_leave(GtkDropTarget *target, gpointer user_data)
{
    (void)target;
    ViewerState *state = (ViewerState *)user_data;
    state->is_drop_hover = FALSE;
    if (state->canvas)
        gtk_widget_queue_draw(state->canvas);
}

static gboolean on_drop_received(GtkDropTarget *target, const GValue *value, double x, double y, gpointer user_data)
{
    (void)target;
    (void)x;
    (void)y;
    ViewerState *state = (ViewerState *)user_data;
    state->is_drop_hover = FALSE;
    if (state->canvas)
        gtk_widget_queue_draw(state->canvas);

    if (G_VALUE_HOLDS(value, GDK_TYPE_FILE_LIST))
    {
        GdkFileList *file_list = g_value_get_boxed(value);
        if (!file_list)
            return FALSE;

        GSList *files = gdk_file_list_get_files(file_list);
        for (GSList *l = files; l != NULL; l = l->next)
        {
            if (try_load_dropped_gfile(state, G_FILE(l->data)))
                return TRUE;
        }
        return FALSE;
    }

    if (G_VALUE_HOLDS(value, G_TYPE_FILE))
    {
        return try_load_dropped_gfile(state, G_FILE(g_value_get_object(value)));
    }

    if (G_VALUE_HOLDS(value, G_TYPE_STRING))
    {
        const char *text = g_value_get_string(value);
        if (!text || *text == '\0')
            return FALSE;

        char **lines = g_strsplit_set(text, "\r\n", -1);
        gboolean loaded = FALSE;
        for (int i = 0; lines && lines[i] != NULL; i++)
        {
            char *line = g_strstrip(lines[i]);
            if (*line == '\0' || *line == '#')
                continue;

            GFile *gf = g_str_has_prefix(line, "file://")
                            ? g_file_new_for_uri(line)
                            : g_file_new_for_path(line);
            loaded = try_load_dropped_gfile(state, gf);
            g_object_unref(gf);
            if (loaded)
                break;
        }
        g_strfreev(lines);
        return loaded;
    }

    return FALSE;
}

/* --- Live Theme Callback --- */
static void on_live_theme_changed(const BlurredTheme *theme, gpointer user_data)
{
    ViewerState *state = (ViewerState *)user_data;
    if (!state)
        return;

    blurred_theme_apply_css(theme, state->window, state->dynamic_css);
    if (state->bg_canvas)
        gtk_widget_queue_draw(state->bg_canvas);
    if (state->canvas)
        gtk_widget_queue_draw(state->canvas);
}

/* --- Header Status & Metadata Sync --- */
void update_viewer_header_info(ViewerState *state)
{
    if (!state)
        return;

    if (state->title_label)
    {
        if (state->current_file)
        {
            char *base = g_filename_display_basename(state->current_file);
            gtk_label_set_text(GTK_LABEL(state->title_label), base);
            g_free(base);
        }
        else
        {
            gtk_label_set_text(GTK_LABEL(state->title_label), "Blurred Viewer");
        }
    }

    if (state->info_label)
    {
        if (state->texture)
        {
            int w = gdk_texture_get_width(state->texture);
            int h = gdk_texture_get_height(state->texture);
            int total = state->image_paths ? (int)state->image_paths->len : 1;
            int idx = (state->current_index >= 0) ? (state->current_index + 1) : 1;
            char *meta = g_strdup_printf("%d × %d   •   %d / %d", w, h, idx, total);
            gtk_label_set_text(GTK_LABEL(state->info_label), meta);
            g_free(meta);
        }
        else
        {
            gtk_label_set_text(GTK_LABEL(state->info_label), "0 × 0");
        }
    }

    if (state->zoom_label)
    {
        int pct = (int)round(state->zoom * 100.0);
        char *ztxt = g_strdup_printf("%d%%", pct);
        gtk_label_set_text(GTK_LABEL(state->zoom_label), ztxt);
        g_free(ztxt);
    }

    if (state->fit_btn)
    {
        gtk_button_set_label(GTK_BUTTON(state->fit_btn), state->fit_to_window ? "1:1" : "Fit");
    }
}

/* --- Mouse Wheel (Next/Prev Image) & Ctrl + Mouse Wheel (Zoom) --- */
static double wheel_nav_accum = 0.0;

static gboolean on_canvas_scroll(GtkEventControllerScroll *ctrl, double dx, double dy, gpointer user_data)
{
    (void)dx;
    ViewerState *state = (ViewerState *)user_data;
    GdkModifierType mods = gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(ctrl));

    if ((mods & GDK_CONTROL_MASK) != 0)
    {
        double anchor_x = state->has_pointer ? state->pointer_x : (gtk_widget_get_width(state->canvas) * 0.5);
        double anchor_y = state->has_pointer ? state->pointer_y : (gtk_widget_get_height(state->canvas) * 0.5);
        double factor = (dy < 0.0) ? 1.18 : (1.0 / 1.18);
        viewer_set_zoom_at_point(state, state->zoom * factor, anchor_x, anchor_y);
        return TRUE;
    }

    wheel_nav_accum += dy;
    if (wheel_nav_accum >= 0.65)
    {
        wheel_nav_accum = 0.0;
        viewer_step_image(state, 1);
    }
    else if (wheel_nav_accum <= -0.65)
    {
        wheel_nav_accum = 0.0;
        viewer_step_image(state, -1);
    }
    return TRUE;
}

static void on_canvas_motion(GtkEventControllerMotion *ctrl, double x, double y, gpointer user_data)
{
    (void)ctrl;
    ViewerState *state = (ViewerState *)user_data;
    state->pointer_x = x;
    state->pointer_y = y;
    state->has_pointer = TRUE;
}

/* --- Middle Mouse Button (MMB) Panning --- */
static void on_mmb_drag_begin(GtkGestureDrag *gesture, double start_x, double start_y, gpointer user_data)
{
    (void)gesture;
    (void)start_x;
    (void)start_y;
    ViewerState *state = (ViewerState *)user_data;
    if (!state->texture)
        return;

    state->is_panning = TRUE;
    state->pan_start_x = state->pan_x;
    state->pan_start_y = state->pan_y;
    gtk_widget_set_cursor_from_name(state->canvas, "grabbing");
}

static void on_mmb_drag_update(GtkGestureDrag *gesture, double offset_x, double offset_y, gpointer user_data)
{
    (void)gesture;
    ViewerState *state = (ViewerState *)user_data;
    if (!state->is_panning)
        return;
    int w = gtk_widget_get_width(state->canvas);
    int h = gtk_widget_get_height(state->canvas);
    state->pan_x = state->pan_start_x + offset_x;
    state->pan_y = state->pan_start_y + offset_y;
    viewer_clamp_pan(state, w, h);
    gtk_widget_queue_draw(state->canvas);
}
static void on_mmb_drag_end(GtkGestureDrag *gesture, double offset_x, double offset_y, gpointer user_data)
{
    (void)gesture;
    (void)offset_x;
    (void)offset_y;
    ViewerState *state = (ViewerState *)user_data;
    state->is_panning = FALSE;
    gtk_widget_set_cursor_from_name(state->canvas, NULL);
}
/* --- Window State & Button Actions --- */
static void on_window_state_changed(GObject *obj, GParamSpec *pspec, gpointer user_data)
{
    (void)pspec;
    GtkWindow *win = GTK_WINDOW(obj);
    GtkWidget *header = GTK_WIDGET(user_data);
    gboolean is_full = gtk_window_is_maximized(win) || gtk_window_is_fullscreen(win);
    if (is_full)
        gtk_widget_add_css_class(header, "is-maximized");
    else
        gtk_widget_remove_css_class(header, "is-maximized");
    gtk_widget_queue_draw(GTK_WIDGET(win));
}
static void on_open_clicked(GtkButton *btn, gpointer user_data)
{
    (void)btn;
    viewer_open_file_dialog((ViewerState *)user_data);
}
static void on_prev_clicked(GtkButton *btn, gpointer user_data)
{
    (void)btn;
    viewer_step_image((ViewerState *)user_data, -1);
}
static void on_next_clicked(GtkButton *btn, gpointer user_data)
{
    (void)btn;
    viewer_step_image((ViewerState *)user_data, 1);
}
static void on_fit_toggle_clicked(GtkButton *btn, gpointer user_data)
{
    (void)btn;
    ViewerState *state = (ViewerState *)user_data;
    if (state->fit_to_window)
        viewer_set_actual_size(state);
    else
        viewer_reset_to_fit(state);
}
static void on_min_clicked(GtkButton *btn, GtkWindow *win)
{
    (void)btn;
    gtk_window_minimize(win);
}
static void on_max_clicked(GtkButton *btn, GtkWindow *win)
{
    (void)btn;
    if (gtk_window_is_fullscreen(win))
        gtk_window_unfullscreen(win);
    else if (gtk_window_is_maximized(win))
        gtk_window_unmaximize(win);
    else
        gtk_window_maximize(win);
}
static void on_close_clicked(GtkButton *btn, GtkWindow *win)
{
    (void)btn;
    gtk_window_close(win);
}
static gboolean on_key_pressed(GtkEventControllerKey *ctrl,
                               guint keyval,
                               guint keycode,
                               GdkModifierType mods,
                               gpointer user_data)
{
    (void)ctrl;
    (void)keycode;
    ViewerState *state = (ViewerState *)user_data;
    gboolean ctrl_held = (mods & GDK_CONTROL_MASK) != 0;
    if (keyval == GDK_KEY_Right || keyval == GDK_KEY_space)
    {
        viewer_step_image(state, 1);
        return TRUE;
    }
    if (keyval == GDK_KEY_Left || keyval == GDK_KEY_BackSpace)
    {
        viewer_step_image(state, -1);
        return TRUE;
    }
    if (keyval == GDK_KEY_plus || keyval == GDK_KEY_equal || keyval == GDK_KEY_KP_Add)
    {
        viewer_set_zoom_at_point(state, state->zoom * 1.25,
                                 gtk_widget_get_width(state->canvas) * 0.5,
                                 gtk_widget_get_height(state->canvas) * 0.5);
        return TRUE;
    }
    if (keyval == GDK_KEY_minus || keyval == GDK_KEY_KP_Subtract)
    {
        viewer_set_zoom_at_point(state, state->zoom / 1.25,
                                 gtk_widget_get_width(state->canvas) * 0.5,
                                 gtk_widget_get_height(state->canvas) * 0.5);
        return TRUE;
    }
    if (keyval == GDK_KEY_f || keyval == GDK_KEY_F)
    {
        viewer_reset_to_fit(state);
        return TRUE;
    }
    if (keyval == GDK_KEY_F11)
    {
        if (gtk_window_is_fullscreen(GTK_WINDOW(state->window)))
            gtk_window_unfullscreen(GTK_WINDOW(state->window));
        else
            gtk_window_fullscreen(GTK_WINDOW(state->window));
        return TRUE;
    }
    if (keyval == GDK_KEY_0 || keyval == GDK_KEY_1 || keyval == GDK_KEY_KP_0)
    {
        viewer_set_actual_size(state);
        return TRUE;
    }
    if (ctrl_held && (keyval == GDK_KEY_o || keyval == GDK_KEY_O))
    {
        viewer_open_file_dialog(state);
        return TRUE;
    }
    if (keyval == GDK_KEY_Escape)
    {
        if (gtk_window_is_fullscreen(GTK_WINDOW(state->window)))
        {
            gtk_window_unfullscreen(GTK_WINDOW(state->window));
            return TRUE;
        }
        gtk_window_close(GTK_WINDOW(state->window));
        return TRUE;
    }
    if (ctrl_held && (keyval == GDK_KEY_q || keyval == GDK_KEY_Q))
    {
        gtk_window_close(GTK_WINDOW(state->window));
        return TRUE;
    }
    return FALSE;
}
static void on_window_destroyed(GtkWidget *widget, gpointer user_data)
{
    (void)widget;
    ViewerState *state = (ViewerState *)user_data;
    if (state->theme_monitor)
    {
        g_file_monitor_cancel(state->theme_monitor);
        g_clear_object(&state->theme_monitor);
    }
    blurred_theme_clear(&state->theme);
    g_clear_object(&state->dynamic_css);
    g_clear_object(&state->texture);
    g_free(state->current_file);
    g_free(state->current_dir);
    if (state->image_paths)
        g_ptr_array_free(state->image_paths, TRUE);
    g_free(state);
}
void activate_viewer_with_path(GtkApplication *app, const char *initial_path)
{
    GtkCssProvider *provider = gtk_css_provider_new();
    if (g_file_test("src/viewer.css", G_FILE_TEST_EXISTS))
        gtk_css_provider_load_from_path(provider, "src/viewer.css");
    else if (g_file_test("viewer.css", G_FILE_TEST_EXISTS))
        gtk_css_provider_load_from_path(provider, "viewer.css");
    else
        gtk_css_provider_load_from_path(provider, DATADIR "/viewer.css");
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(),
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_USER);
    g_object_unref(provider);
    ViewerState *state = g_new0(ViewerState, 1);
    state->fit_to_window = TRUE;
    state->zoom = 1.0;
    state->dynamic_css = gtk_css_provider_new();
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(),
        GTK_STYLE_PROVIDER(state->dynamic_css),
        GTK_STYLE_PROVIDER_PRIORITY_USER + 1);
    blurred_theme_load(&state->theme);
    state->theme_monitor = blurred_theme_watch(&state->theme, on_live_theme_changed, state);
    GtkWidget *window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(window), "Blurred Viewer");
    gtk_window_set_default_size(GTK_WINDOW(window), 1120, 720);
    gtk_widget_set_size_request(window, 680, 440);
    gtk_window_set_decorated(GTK_WINDOW(window), FALSE);
    state->window = window;
    g_signal_connect(window, "destroy", G_CALLBACK(on_window_destroyed), state);
    GtkEventController *key_ctrl = gtk_event_controller_key_new();
    g_signal_connect(key_ctrl, "key-pressed", G_CALLBACK(on_key_pressed), state);
    gtk_widget_add_controller(window, key_ctrl);
    GtkWidget *overlay = gtk_overlay_new();
    gtk_window_set_child(GTK_WINDOW(window), overlay);
    GtkDropTarget *drop_target = gtk_drop_target_new(G_TYPE_INVALID, GDK_ACTION_COPY);
    GType drop_types[] = {GDK_TYPE_FILE_LIST, G_TYPE_FILE, G_TYPE_STRING};
    gtk_drop_target_set_gtypes(drop_target, drop_types, G_N_ELEMENTS(drop_types));
    g_signal_connect(drop_target, "enter", G_CALLBACK(on_drop_enter), state);
    g_signal_connect(drop_target, "leave", G_CALLBACK(on_drop_leave), state);
    g_signal_connect(drop_target, "drop", G_CALLBACK(on_drop_received), state);
    gtk_widget_add_controller(overlay, GTK_EVENT_CONTROLLER(drop_target));
    GtkEventController *border_motion = gtk_event_controller_motion_new();
    gtk_event_controller_set_propagation_phase(border_motion, GTK_PHASE_CAPTURE);
    g_signal_connect(border_motion, "motion", G_CALLBACK(on_window_border_motion), window);
    gtk_widget_add_controller(overlay, border_motion);
    GtkGesture *border_click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(border_click), GDK_BUTTON_PRIMARY);
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(border_click), GTK_PHASE_CAPTURE);
    g_signal_connect(border_click, "pressed", G_CALLBACK(on_window_border_pressed), window);
    gtk_widget_add_controller(overlay, GTK_EVENT_CONTROLLER(border_click));
    /* Base layer: Translucent superellipse glass backdrop */
    GtkWidget *bg_canvas = gtk_drawing_area_new();
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(bg_canvas), on_draw_viewer_squircle, state, NULL);
    gtk_overlay_set_child(GTK_OVERLAY(overlay), bg_canvas);
    state->bg_canvas = bg_canvas;
    /* Single Foreground Container (exact same architecture as blurred-settings & Blurred-files) */
    GtkWidget *main_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_hexpand(main_vbox, TRUE);
    gtk_widget_set_vexpand(main_vbox, TRUE);
    /* Concave Header Bar */
    GtkWidget *win_handle = gtk_window_handle_new();
    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_add_css_class(header, "viewer-header-bar");
    gtk_window_handle_set_child(GTK_WINDOW_HANDLE(win_handle), header);
    g_signal_connect(window, "notify::maximized", G_CALLBACK(on_window_state_changed), header);
    g_signal_connect(window, "notify::fullscreened", G_CALLBACK(on_window_state_changed), header);
    GtkWidget *open_btn = gtk_button_new_with_label("Open");
    gtk_widget_add_css_class(open_btn, "viewer-pill-btn");
    gtk_widget_set_valign(open_btn, GTK_ALIGN_CENTER);
    g_signal_connect(open_btn, "clicked", G_CALLBACK(on_open_clicked), state);
    GtkWidget *prev_btn = gtk_button_new_from_icon_name("go-previous-symbolic");
    GtkWidget *next_btn = gtk_button_new_from_icon_name("go-next-symbolic");
    gtk_widget_remove_css_class(prev_btn, "circular");
    gtk_widget_remove_css_class(next_btn, "circular");
    gtk_widget_add_css_class(prev_btn, "viewer-nav-btn");
    gtk_widget_add_css_class(next_btn, "viewer-nav-btn");
    gtk_widget_set_size_request(prev_btn, 30, 30);
    gtk_widget_set_size_request(next_btn, 30, 30);
    state->prev_btn = prev_btn;
    state->next_btn = next_btn;
    g_signal_connect(prev_btn, "clicked", G_CALLBACK(on_prev_clicked), state);
    g_signal_connect(next_btn, "clicked", G_CALLBACK(on_next_clicked), state);
    GtkWidget *nav_group = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(nav_group, "joined-btn-group");
    gtk_widget_set_valign(nav_group, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(nav_group), prev_btn);
    gtk_box_append(GTK_BOX(nav_group), next_btn);
    GtkWidget *title_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    gtk_widget_set_hexpand(title_box, TRUE);
    gtk_widget_set_halign(title_box, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(title_box, GTK_ALIGN_CENTER);
    GtkWidget *title_lbl = gtk_label_new("Blurred Viewer");
    gtk_widget_add_css_class(title_lbl, "viewer-title-label");
    gtk_label_set_ellipsize(GTK_LABEL(title_lbl), PANGO_ELLIPSIZE_MIDDLE);
    state->title_label = title_lbl;
    GtkWidget *info_lbl = gtk_label_new("0 × 0");
    gtk_widget_add_css_class(info_lbl, "viewer-meta-label");
    state->info_label = info_lbl;
    gtk_box_append(GTK_BOX(title_box), title_lbl);
    gtk_box_append(GTK_BOX(title_box), info_lbl);
    GtkWidget *zoom_lbl = gtk_label_new("100%");
    gtk_widget_add_css_class(zoom_lbl, "viewer-zoom-badge");
    gtk_widget_set_valign(zoom_lbl, GTK_ALIGN_CENTER);
    state->zoom_label = zoom_lbl;
    GtkWidget *fit_btn = gtk_button_new_with_label("1:1");
    gtk_widget_add_css_class(fit_btn, "viewer-pill-btn");
    gtk_widget_add_css_class(fit_btn, "always-glow");
    gtk_widget_set_valign(fit_btn, GTK_ALIGN_CENTER);
    state->fit_btn = fit_btn;
    g_signal_connect(fit_btn, "clicked", G_CALLBACK(on_fit_toggle_clicked), state);
    GtkWidget *min_btn = gtk_button_new_from_icon_name("window-minimize-symbolic");
    GtkWidget *max_btn = gtk_button_new_from_icon_name("window-maximize-symbolic");
    GtkWidget *close_btn = gtk_button_new_from_icon_name("window-close-symbolic");
    gtk_widget_add_css_class(min_btn, "viewer-win-btn");
    gtk_widget_add_css_class(max_btn, "viewer-win-btn");
    gtk_widget_add_css_class(close_btn, "viewer-win-btn");
    gtk_widget_set_size_request(min_btn, 30, 30);
    gtk_widget_set_size_request(max_btn, 30, 30);
    gtk_widget_set_size_request(close_btn, 30, 30);
    g_signal_connect(min_btn, "clicked", G_CALLBACK(on_min_clicked), window);
    g_signal_connect(max_btn, "clicked", G_CALLBACK(on_max_clicked), window);
    g_signal_connect(close_btn, "clicked", G_CALLBACK(on_close_clicked), window);
    GtkWidget *win_ctrl_group = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_set_valign(win_ctrl_group, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_start(win_ctrl_group, 8);
    gtk_box_append(GTK_BOX(win_ctrl_group), min_btn);
    gtk_box_append(GTK_BOX(win_ctrl_group), max_btn);
    gtk_box_append(GTK_BOX(win_ctrl_group), close_btn);
    gtk_box_append(GTK_BOX(header), open_btn);
    gtk_box_append(GTK_BOX(header), nav_group);
    gtk_box_append(GTK_BOX(header), title_box);
    gtk_box_append(GTK_BOX(header), zoom_lbl);
    gtk_box_append(GTK_BOX(header), fit_btn);
    gtk_box_append(GTK_BOX(header), win_ctrl_group);
    /* Image Canvas packed directly below header inside main_vbox */
    GtkWidget *canvas = gtk_drawing_area_new();
    gtk_widget_set_hexpand(canvas, TRUE);
    gtk_widget_set_vexpand(canvas, TRUE);
    gtk_widget_set_overflow(canvas, GTK_OVERFLOW_VISIBLE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(canvas), on_draw_image_canvas, state, NULL);
    state->canvas = canvas;
    GtkEventController *canvas_motion = gtk_event_controller_motion_new();
    g_signal_connect(canvas_motion, "motion", G_CALLBACK(on_canvas_motion), state);
    gtk_widget_add_controller(canvas, canvas_motion);
    GtkEventController *canvas_scroll = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
    g_signal_connect(canvas_scroll, "scroll", G_CALLBACK(on_canvas_scroll), state);
    gtk_widget_add_controller(canvas, canvas_scroll);
    GtkGesture *mmb_drag = gtk_gesture_drag_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(mmb_drag), GDK_BUTTON_MIDDLE);
    g_signal_connect(mmb_drag, "drag-begin", G_CALLBACK(on_mmb_drag_begin), state);
    g_signal_connect(mmb_drag, "drag-update", G_CALLBACK(on_mmb_drag_update), state);
    g_signal_connect(mmb_drag, "drag-end", G_CALLBACK(on_mmb_drag_end), state);
    gtk_widget_add_controller(canvas, GTK_EVENT_CONTROLLER(mmb_drag));
    gtk_box_append(GTK_BOX(main_vbox), win_handle);
    gtk_box_append(GTK_BOX(main_vbox), canvas);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), main_vbox);
    blurred_theme_apply_css(&state->theme, window, state->dynamic_css);
    load_image_and_directory(state, initial_path);
    gtk_window_present(GTK_WINDOW(window));
}
void activate_viewer(GtkApplication *app, gpointer user_data)
{
    (void)user_data;
    activate_viewer_with_path(app, NULL);
}