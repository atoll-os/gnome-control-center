#include <config.h>
#include <adwaita.h>

#include "cc-mouse-resources.h"
#include "cc-mouse-test.h"

int
main (int argc, char **argv)
{
    GtkWidget *window;

    adw_init ();

    window = adw_window_new ();
    gtk_window_present (GTK_WINDOW (window));
    adw_dialog_present (cc_mouse_test_new (), window);

    while (g_list_model_get_n_items (gtk_window_get_toplevels ()) > 0)
        g_main_context_iteration (NULL, TRUE);

    return 0;
}
