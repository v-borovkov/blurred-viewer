#include "viewer.h"
#include <string.h>

gboolean is_supported_image_file(const char *path)
{
    if (!path || *path == '\0')
        return FALSE;

    gboolean uncertain = FALSE;
    char *ctype = g_content_type_guess(path, NULL, 0, &uncertain);
    gboolean is_img = FALSE;

    if (ctype)
    {
        is_img = g_str_has_prefix(ctype, "image/");
        g_free(ctype);
    }

    if (!is_img)
    {
        char *lower = g_ascii_strdown(path, -1);
        is_img = g_str_has_suffix(lower, ".png") ||
                 g_str_has_suffix(lower, ".jpg") ||
                 g_str_has_suffix(lower, ".jpeg") ||
                 g_str_has_suffix(lower, ".webp") ||
                 g_str_has_suffix(lower, ".gif") ||
                 g_str_has_suffix(lower, ".bmp") ||
                 g_str_has_suffix(lower, ".tiff") ||
                 g_str_has_suffix(lower, ".tif") ||
                 g_str_has_suffix(lower, ".svg") ||
                 g_str_has_suffix(lower, ".avif") ||
                 g_str_has_suffix(lower, ".jxl");
        g_free(lower);
    }

    return is_img;
}

static gint compare_natural_paths(gconstpointer a, gconstpointer b)
{
    const char *pa = *(const char *const *)a;
    const char *pb = *(const char *const *)b;
    char *ka = g_utf8_collate_key_for_filename(pa, -1);
    char *kb = g_utf8_collate_key_for_filename(pb, -1);
    int cmp = strcmp(ka, kb);
    g_free(ka);
    g_free(kb);
    return cmp;
}

static void scan_directory_images(ViewerState *state, const char *dir_path)
{
    if (state->image_paths)
    {
        g_ptr_array_free(state->image_paths, TRUE);
    }
    state->image_paths = g_ptr_array_new_with_free_func(g_free);
    state->current_index = -1;

    if (!dir_path || !g_file_test(dir_path, G_FILE_TEST_IS_DIR))
        return;

    GDir *dir = g_dir_open(dir_path, 0, NULL);
    if (!dir)
        return;

    const char *entry;
    while ((entry = g_dir_read_name(dir)) != NULL)
    {
        if (entry[0] == '.')
            continue;
        char *full = g_build_filename(dir_path, entry, NULL);
        if (g_file_test(full, G_FILE_TEST_IS_REGULAR) && is_supported_image_file(full))
        {
            g_ptr_array_add(state->image_paths, full);
        }
        else
        {
            g_free(full);
        }
    }
    g_dir_close(dir);

    g_ptr_array_sort(state->image_paths, compare_natural_paths);

    if (state->current_file)
    {
        for (guint i = 0; i < state->image_paths->len; i++)
        {
            const char *cand = (const char *)g_ptr_array_index(state->image_paths, i);
            if (g_strcmp0(cand, state->current_file) == 0)
            {
                state->current_index = (int)i;
                break;
            }
        }
    }
}

static void load_texture_from_path(ViewerState *state, const char *file_path)
{
    g_clear_object(&state->texture);

    /* Duplicate before freeing so callers passing state->current_file never trigger UAF */
    char *new_file = g_strdup(file_path);
    g_free(state->current_file);
    state->current_file = new_file;

    if (state->current_file && g_file_test(state->current_file, G_FILE_TEST_IS_REGULAR))
    {
        GFile *gf = g_file_new_for_path(state->current_file);
        GError *err = NULL;
        state->texture = gdk_texture_new_from_file(gf, &err);
        if (err)
        {
            g_warning("Failed to load image %s: %s", state->current_file, err->message);
            g_error_free(err);
        }
        g_object_unref(gf);
    }

    /* Always start each new image fitted cleanly inside the current window */
    state->fit_to_window = TRUE;
    state->pan_x = 0.0;
    state->pan_y = 0.0;

    int w = state->canvas ? gtk_widget_get_width(state->canvas) : 0;
    int h = state->canvas ? gtk_widget_get_height(state->canvas) : 0;
    state->zoom = viewer_compute_fit_scale(state, w, h);

    update_viewer_header_info(state);
    if (state->canvas)
    {
        gtk_widget_queue_draw(state->canvas);
    }
}

void load_image_and_directory(ViewerState *state, const char *path)
{
    if (!state)
        return;

    const char *target = path;
    char *pictures_fallback = NULL;
    if (!target || *target == '\0')
    {
        const char *pic = g_get_user_special_dir(G_USER_DIRECTORY_PICTURES);
        pictures_fallback = g_strdup(pic ? pic : g_get_home_dir());
        target = pictures_fallback;
    }

    if (g_file_test(target, G_FILE_TEST_IS_DIR))
    {
        g_free(state->current_dir);
        state->current_dir = g_strdup(target);
        g_free(state->current_file);
        state->current_file = NULL;

        scan_directory_images(state, state->current_dir);
        if (state->image_paths && state->image_paths->len > 0)
        {
            state->current_index = 0;
            const char *first = (const char *)g_ptr_array_index(state->image_paths, 0);
            load_texture_from_path(state, first);
        }
        else
        {
            load_texture_from_path(state, NULL);
        }
    }
    else if (g_file_test(target, G_FILE_TEST_IS_REGULAR))
    {
        char *abs_path = g_canonicalize_filename(target, NULL);
        char *dir = g_path_get_dirname(abs_path);

        g_free(state->current_dir);
        state->current_dir = dir;
        g_free(state->current_file);
        state->current_file = abs_path;

        scan_directory_images(state, state->current_dir);
        load_texture_from_path(state, state->current_file);
    }

    g_free(pictures_fallback);
}

void viewer_step_image(ViewerState *state, int delta)
{
    if (!state || !state->image_paths || state->image_paths->len == 0)
        return;

    int total = (int)state->image_paths->len;
    int next = (state->current_index + delta) % total;
    if (next < 0)
        next += total;

    state->current_index = next;
    const char *next_path = (const char *)g_ptr_array_index(state->image_paths, (guint)next);
    load_texture_from_path(state, next_path);
}

static void on_file_dialog_open_cb(GObject *source, GAsyncResult *res, gpointer user_data)
{
    GtkFileDialog *dialog = GTK_FILE_DIALOG(source);
    ViewerState *state = (ViewerState *)user_data;
    GFile *file = gtk_file_dialog_open_finish(dialog, res, NULL);
    if (file)
    {
        char *path = g_file_get_path(file);
        if (path)
        {
            load_image_and_directory(state, path);
            g_free(path);
        }
        g_object_unref(file);
    }
}

void viewer_open_file_dialog(ViewerState *state)
{
    GtkFileDialog *dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog, "Open Image");

    GtkFileFilter *filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, "Images");
    gtk_file_filter_add_mime_type(filter, "image/*");
    gtk_file_dialog_set_default_filter(dialog, filter);
    g_object_unref(filter);

    if (state->current_dir && g_file_test(state->current_dir, G_FILE_TEST_IS_DIR))
    {
        GFile *init_dir = g_file_new_for_path(state->current_dir);
        gtk_file_dialog_set_initial_folder(dialog, init_dir);
        g_object_unref(init_dir);
    }

    gtk_file_dialog_open(dialog, GTK_WINDOW(state->window), NULL, on_file_dialog_open_cb, state);
    g_object_unref(dialog);
}