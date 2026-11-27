#include "viewer.h"

static void on_open(GtkApplication *app,
                    GFile **files,
                    gint n_files,
                    const gchar *hint,
                    gpointer user_data)
{
    (void)hint;
    (void)user_data;

    char *target_path = NULL;
    if (n_files > 0 && files != NULL)
    {
        target_path = g_file_get_path(files[0]);
    }

    activate_viewer_with_path(app, target_path);
    g_free(target_path);
}

int main(int argc, char **argv)
{
    g_setenv("GSK_RENDERER", "gl", FALSE);
    g_setenv("GTK_A11Y", "none", FALSE);

    GtkApplication *app = gtk_application_new("com.github.blurredviewer", G_APPLICATION_HANDLES_OPEN);
    g_signal_connect(app, "activate", G_CALLBACK(activate_viewer), NULL);
    g_signal_connect(app, "open", G_CALLBACK(on_open), NULL);

    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}