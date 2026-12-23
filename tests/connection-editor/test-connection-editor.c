/*
 * The network details in a window of a phone's width (see test-connection-editor.sh): they fit, and "done" comes once,
 * with whether the connection was changed.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "config.h"

#include <NetworkManager.h>
#include <adwaita.h>

#include "panels/network/connection-editor/net-connection-editor.h"

#define WIDTH 360

typedef struct {
    guint calls;
    gboolean success;
} Done;

static NMClient *client;
static GtkWidget *window;

/* until CONDITION holds, for 5 s at most */
#define wait_for(condition) \
    G_STMT_START { \
        for (int i = 0; i < 2500 && !(condition); i++) { \
            if (!g_main_context_iteration (NULL, FALSE)) \
                g_usleep (2000); \
        } \
        g_assert_true (condition); \
    } G_STMT_END

static void
done_cb (NetConnectionEditor *editor, gboolean success, Done *done)
{
    done->calls++;
    done->success = success;
}

/* the first mapped widget of TYPE under WIDGET, with LABEL if it is not NULL */
static GtkWidget *
find (GtkWidget *widget, GType type, const char *label)
{
    if (g_type_is_a (G_OBJECT_TYPE (widget), type) && gtk_widget_get_mapped (widget)) {
        g_autofree char *text = NULL;

        if (label != NULL)
            g_object_get (widget, "label", &text, NULL);
        if (label == NULL || g_strcmp0 (text, label) == 0)
            return widget;
    }
    for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
        GtkWidget *found = find (child, type, label);

        if (found != NULL)
            return found;
    }

    return NULL;
}

static NMConnection *
get_connection (void)
{
    return NM_CONNECTION (nm_client_get_connection_by_id (client, "Harbour"));
}

static gboolean
autoconnects (void)
{
    return nm_setting_connection_get_autoconnect (nm_connection_get_setting_connection (get_connection ()));
}

static NetConnectionEditor *
open_editor (Done *done)
{
    NetConnectionEditor *editor = net_connection_editor_new (get_connection (), NULL, NULL, client);

    g_signal_connect (editor, "done", G_CALLBACK (done_cb), done);
    adw_dialog_present (ADW_DIALOG (editor), window);
    wait_for (find (GTK_WIDGET (editor), GTK_TYPE_CHECK_BUTTON, NULL) != NULL);

    return editor;
}

static void
test_fits (void)
{
    Done done = { 0 };
    NetConnectionEditor *editor = open_editor (&done);
    GtkNotebook *notebook = GTK_NOTEBOOK (find (GTK_WIDGET (editor), GTK_TYPE_NOTEBOOK, NULL));
    int width = gtk_widget_get_width (window);

    g_assert_cmpint (width, <=, WIDTH);
    /* without the last page, 802.1X: the form there is libnma's, and wider */
    for (int i = 0; i < gtk_notebook_get_n_pages (notebook) - 1; i++) {
        GtkWidget *page = gtk_notebook_get_nth_page (notebook, i);
        GtkWidget *scroller;
        GtkAdjustment *adjustment;

        gtk_notebook_set_current_page (notebook, i);
        wait_for (gtk_widget_get_mapped (page) && gtk_widget_get_width (page) > 0);
        scroller = find (page, GTK_TYPE_SCROLLED_WINDOW, NULL);
        if (scroller == NULL)
            continue;
        adjustment = gtk_scrolled_window_get_hadjustment (GTK_SCROLLED_WINDOW (scroller));
        g_test_message ("page %d: %g of %d px", i, gtk_adjustment_get_upper (adjustment), width);
        g_assert_cmpfloat (gtk_adjustment_get_upper (adjustment), <=, width);
    }

    adw_dialog_force_close (ADW_DIALOG (editor));
}

static void
test_cancel (void)
{
    Done done = { 0 };
    NetConnectionEditor *editor = open_editor (&done);
    GtkWidget *check = find (GTK_WIDGET (editor), GTK_TYPE_CHECK_BUTTON, "Connect _automatically");
    gboolean before = autoconnects ();

    g_object_add_weak_pointer (G_OBJECT (editor), (gpointer *) &editor);
    gtk_check_button_set_active (GTK_CHECK_BUTTON (check), !before);
    g_signal_emit_by_name (find (GTK_WIDGET (editor), GTK_TYPE_BUTTON, "_Cancel"), "clicked");
    wait_for (editor == NULL);

    g_assert_cmpuint (done.calls, ==, 1);
    g_assert_false (done.success);
    g_assert_true (autoconnects () == before);
}

static void
test_apply (void)
{
    Done done = { 0 };
    NetConnectionEditor *editor = open_editor (&done);
    GtkWidget *check = find (GTK_WIDGET (editor), GTK_TYPE_CHECK_BUTTON, "Connect _automatically");
    GtkWidget *apply = find (GTK_WIDGET (editor), GTK_TYPE_BUTTON, "_Apply");
    gboolean before = autoconnects ();

    g_object_add_weak_pointer (G_OBJECT (editor), (gpointer *) &editor);
    gtk_check_button_set_active (GTK_CHECK_BUTTON (check), !before);
    wait_for (gtk_widget_get_sensitive (apply));
    g_signal_emit_by_name (apply, "clicked");
    wait_for (editor == NULL);

    g_assert_cmpuint (done.calls, ==, 1);
    g_assert_true (done.success);
    wait_for (autoconnects () != before);
}

int
main (int argc, char **argv)
{
    g_autoptr (GError) error = NULL;

    gtk_test_init (&argc, &argv, NULL);
    adw_init ();
    client = nm_client_new (NULL, &error);
    g_assert_no_error (error);
    window = adw_window_new ();
    gtk_window_set_decorated (GTK_WINDOW (window), FALSE);
    gtk_window_set_default_size (GTK_WINDOW (window), WIDTH, 780);
    gtk_window_present (GTK_WINDOW (window));
    wait_for (gtk_widget_get_width (window) > 0 && get_connection () != NULL);

    g_test_add_func ("/connection-editor/fits", test_fits);
    g_test_add_func ("/connection-editor/cancel", test_cancel);
    g_test_add_func ("/connection-editor/apply", test_apply);

    return g_test_run ();
}
