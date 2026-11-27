#include "../src/viewer.h"
#include <glib/gstdio.h>
#include <math.h>
#include <string.h>

static char *create_temp_png(const char *dir, const char *filename, int w, int h)
{
    char *path = g_build_filename(dir, filename, NULL);
    GdkPixbuf *pb = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, w, h);
    gdk_pixbuf_fill(pb, 0xff6b00ff);
    GError *err = NULL;
    gboolean ok = gdk_pixbuf_save(pb, path, "png", &err, NULL);
    g_assert_no_error(err);
    g_assert_true(ok);
    g_object_unref(pb);
    return path;
}

static void free_viewer_state(ViewerState *state)
{
    if (!state)
        return;
    g_clear_object(&state->texture);
    g_free(state->current_file);
    g_free(state->current_dir);
    if (state->image_paths)
        g_ptr_array_free(state->image_paths, TRUE);
    g_free(state);
}

static void flush_gtk_events(void)
{
    while (g_main_context_pending(NULL))
    {
        g_main_context_iteration(NULL, FALSE);
    }
}

static void test_supported_image_extensions(void)
{
    g_assert_true(is_supported_image_file("/tmp/photo.png"));
    g_assert_true(is_supported_image_file("/tmp/photo.JPG"));
    g_assert_true(is_supported_image_file("/tmp/photo.jpeg"));
    g_assert_true(is_supported_image_file("/tmp/photo.webp"));
    g_assert_true(is_supported_image_file("/tmp/photo.avif"));
    g_assert_true(is_supported_image_file("/tmp/photo.jxl"));
    g_assert_true(is_supported_image_file("/tmp/vector.svg"));

    g_assert_false(is_supported_image_file(NULL));
    g_assert_false(is_supported_image_file(""));
    g_assert_false(is_supported_image_file("/tmp/document.pdf"));
    g_assert_false(is_supported_image_file("/tmp/archive.tar.gz"));
    g_assert_false(is_supported_image_file("/tmp/source.c"));
}

static void test_directory_scan_and_stepping(void)
{
    GError *err = NULL;
    char *tmp_dir = g_dir_make_tmp("blurred_viewer_test_XXXXXX", &err);
    g_assert_no_error(err);
    g_assert_nonnull(tmp_dir);

    /* Create out-of-order natural names + a hidden image + a non-image file */
    char *p10 = create_temp_png(tmp_dir, "img10.png", 64, 64);
    char *p2 = create_temp_png(tmp_dir, "img2.png", 64, 64);
    char *p1 = create_temp_png(tmp_dir, "img1.png", 64, 64);
    char *hidden = create_temp_png(tmp_dir, ".hidden.png", 64, 64);

    char *txt_path = g_build_filename(tmp_dir, "notes.txt", NULL);
    g_file_set_contents(txt_path, "ignore me", -1, &err);
    g_assert_no_error(err);

    /* Open a single regular file directly (exercises abs_path / current_file path) */
    ViewerState *state = g_new0(ViewerState, 1);
    load_image_and_directory(state, p2);

    g_assert_cmpstr(state->current_file, ==, p2);
    g_assert_nonnull(state->image_paths);
    g_assert_cmpuint(state->image_paths->len, ==, 3);
    g_assert_cmpstr((const char *)g_ptr_array_index(state->image_paths, 0), ==, p1);
    g_assert_cmpstr((const char *)g_ptr_array_index(state->image_paths, 1), ==, p2);
    g_assert_cmpstr((const char *)g_ptr_array_index(state->image_paths, 2), ==, p10);
    g_assert_cmpint(state->current_index, ==, 1);
    g_assert_nonnull(state->texture);
    g_assert_cmpint(gdk_texture_get_width(state->texture), ==, 64);
    g_assert_cmpint(gdk_texture_get_height(state->texture), ==, 64);

    /* Step forward -> img10.png */
    viewer_step_image(state, 1);
    g_assert_cmpint(state->current_index, ==, 2);
    g_assert_cmpstr(state->current_file, ==, p10);

    /* Wrap forward -> img1.png */
    viewer_step_image(state, 1);
    g_assert_cmpint(state->current_index, ==, 0);
    g_assert_cmpstr(state->current_file, ==, p1);

    /* Wrap backward -> img10.png */
    viewer_step_image(state, -1);
    g_assert_cmpint(state->current_index, ==, 2);
    g_assert_cmpstr(state->current_file, ==, p10);

    free_viewer_state(state);

    g_unlink(p1);
    g_unlink(p2);
    g_unlink(p10);
    g_unlink(hidden);
    g_unlink(txt_path);
    g_rmdir(tmp_dir);

    g_free(p1);
    g_free(p2);
    g_free(p10);
    g_free(hidden);
    g_free(txt_path);
    g_free(tmp_dir);
}

static void test_fit_scale_and_pan_clamping(void)
{
    GError *err = NULL;
    char *tmp_dir = g_dir_make_tmp("blurred_viewer_geom_XXXXXX", &err);
    g_assert_no_error(err);

    /* Large 2000x1000 image in a 1024x768 viewport: (1024 - 84) / 2000 = 0.47 */
    char *big_path = create_temp_png(tmp_dir, "big.png", 2000, 1000);
    ViewerState *state = g_new0(ViewerState, 1);
    load_image_and_directory(state, big_path);

    double fit = viewer_compute_fit_scale(state, 1024, 768);
    g_assert_cmpfloat_with_epsilon(fit, 0.47, 1e-4);

    /* Small 200x100 image must never auto-upscale above 1.0 */
    char *small_path = create_temp_png(tmp_dir, "small.png", 200, 100);
    load_image_and_directory(state, small_path);
    double small_fit = viewer_compute_fit_scale(state, 1024, 768);
    g_assert_cmpfloat_with_epsilon(small_fit, 1.0, 1e-6);

    /* At 1.0 zoom (200x100 inside 1024x768), pan must clamp to 0 */
    state->zoom = 1.0;
    state->pan_x = 300.0;
    state->pan_y = -250.0;
    viewer_clamp_pan(state, 1024, 768);
    g_assert_cmpfloat_with_epsilon(state->pan_x, 0.0, 1e-6);
    g_assert_cmpfloat_with_epsilon(state->pan_y, 0.0, 1e-6);

    /* At 10.0 zoom (2000x1000 inside 1024x768 with 28px outer pad), max pan is (2000 - 996)/2 = 502 and (1000 - 740)/2 = 130 */
    state->zoom = 10.0;
    state->pan_x = 999.0;
    state->pan_y = -999.0;
    viewer_clamp_pan(state, 1024, 768);
    g_assert_cmpfloat_with_epsilon(state->pan_x, 502.0, 1e-4);
    g_assert_cmpfloat_with_epsilon(state->pan_y, -130.0, 1e-4);

    free_viewer_state(state);

    g_unlink(big_path);
    g_unlink(small_path);
    g_rmdir(tmp_dir);
    g_free(big_path);
    g_free(small_path);
    g_free(tmp_dir);
}

static void test_widget_zoom_and_cairo_draw(void)
{
    GError *err = NULL;
    char *tmp_dir = g_dir_make_tmp("blurred_viewer_ui_XXXXXX", &err);
    g_assert_no_error(err);
    char *img_path = create_temp_png(tmp_dir, "sample.png", 800, 600);

    ViewerState *state = g_new0(ViewerState, 1);
    state->canvas = gtk_drawing_area_new();
    g_object_ref_sink(state->canvas);
    gtk_widget_set_size_request(state->canvas, 800, 600);

    GtkWidget *win = gtk_window_new();
    gtk_window_set_decorated(GTK_WINDOW(win), FALSE);
    gtk_window_set_default_size(GTK_WINDOW(win), 800, 600);
    gtk_window_set_child(GTK_WINDOW(win), state->canvas);
    gtk_widget_realize(win);

    /* Synchronously measure & allocate 800x600 without CSD titlebar */
    int min_sz = 0, nat_sz = 0;
    gtk_widget_measure(win, GTK_ORIENTATION_HORIZONTAL, -1, &min_sz, &nat_sz, NULL, NULL);
    gtk_widget_measure(win, GTK_ORIENTATION_VERTICAL, 800, &min_sz, &nat_sz, NULL, NULL);
    gtk_widget_allocate(win, 800, 600, -1, NULL);

    g_assert_cmpint(gtk_widget_get_width(state->canvas), ==, 800);
    g_assert_cmpint(gtk_widget_get_height(state->canvas), ==, 600);

    load_image_and_directory(state, img_path);
    viewer_set_actual_size(state);
    g_assert_false(state->fit_to_window);
    g_assert_cmpfloat_with_epsilon(state->zoom, 1.0, 1e-6);

    /* Zoom in to 200% */
    viewer_set_zoom_at_point(state, 2.0, 400.0, 300.0);
    g_assert_cmpfloat_with_epsilon(state->zoom, 2.0, 1e-6);

    /* Clamp upper bound at 1600% (16.0) */
    viewer_set_zoom_at_point(state, 50.0, 400.0, 300.0);
    g_assert_cmpfloat_with_epsilon(state->zoom, 16.0, 1e-6);

    /* Smoke-test custom superellipse + clipped zoomed canvas Cairo rendering */
    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 900, 650);
    cairo_t *cr = cairo_create(surf);
    on_draw_viewer_squircle(GTK_DRAWING_AREA(state->canvas), cr, 900, 650, NULL);
    on_draw_image_canvas(GTK_DRAWING_AREA(state->canvas), cr, 800, 600, state);
    g_assert_cmpint(cairo_status(cr), ==, CAIRO_STATUS_SUCCESS);

    /* Reset back to fit */
    viewer_reset_to_fit(state);
    g_assert_true(state->fit_to_window);
    g_assert_cmpfloat_with_epsilon(state->pan_x, 0.0, 1e-6);
    g_assert_cmpfloat_with_epsilon(state->pan_y, 0.0, 1e-6);

    cairo_destroy(cr);
    cairo_surface_destroy(surf);

    gtk_window_destroy(GTK_WINDOW(win));
    flush_gtk_events();
    g_object_unref(state->canvas);
    free_viewer_state(state);

    g_unlink(img_path);
    g_rmdir(tmp_dir);
    g_free(img_path);
    g_free(tmp_dir);
}

int main(int argc, char **argv)
{
    g_setenv("GSK_RENDERER", "cairo", TRUE);
    g_setenv("GTK_A11Y", "none", TRUE);
    gtk_test_init(&argc, &argv, NULL);

    g_test_add_func("/viewer/supported_extensions", test_supported_image_extensions);
    g_test_add_func("/viewer/directory_scan_and_stepping", test_directory_scan_and_stepping);
    g_test_add_func("/viewer/fit_scale_and_pan_clamping", test_fit_scale_and_pan_clamping);
    g_test_add_func("/viewer/widget_zoom_and_cairo_draw", test_widget_zoom_and_cairo_draw);

    return g_test_run();
}