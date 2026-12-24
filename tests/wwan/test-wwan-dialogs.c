/*
 * The Mobile Network panel's dialogs in a window of a phone's width, with large text (see test-wwan-dialogs.sh): they
 * fit, they open with what the modem has, and a scan for networks starts with the first tap.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "config.h"

#include <NetworkManager.h>
#include <adwaita.h>
#include <libmm-glib.h>

#include "panels/wwan/cc-wwan-device.h"
#include "panels/wwan/cc-wwan-mode-dialog.h"
#include "panels/wwan/cc-wwan-network-dialog.h"
#include "panels/wwan/cc-wwan-sim-lock-dialog.h"

#define WIDTH 360

/* the panel registers it when it opens; from its generated header, which may not be there yet */
GResource *cc_wwan_get_resource (void);

static CcWwanDevice *device;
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

static GtkWidget *
open_dialog (AdwDialog *dialog)
{
    int minimum;

    adw_dialog_present (dialog, window);
    wait_for (find (GTK_WIDGET (dialog), GTK_TYPE_LIST_BOX_ROW, NULL) != NULL);
    gtk_widget_measure (adw_dialog_get_child (dialog), GTK_ORIENTATION_HORIZONTAL, -1, &minimum, NULL, NULL, NULL);
    g_assert_cmpint (minimum, <=, WIDTH);

    return GTK_WIDGET (dialog);
}

static void
test_mode (void)
{
    GtkWidget *dialog = open_dialog (cc_wwan_mode_dialog_new (device));
    GtkWidget *check = find (dialog, GTK_TYPE_IMAGE, NULL);

    /* the first row is the one the modem is set to */
    g_assert_nonnull (check);
    g_assert_nonnull (find (gtk_widget_get_parent (check), GTK_TYPE_LABEL, "2G, 3G, 4G, 5G (Preferred)"));

    adw_dialog_force_close (ADW_DIALOG (dialog));
}

static void
test_network (void)
{
    GtkWidget *dialog = open_dialog (cc_wwan_network_dialog_new (device));
    GtkWidget *automatic = find (dialog, ADW_TYPE_SWITCH_ROW, NULL);
    GtkWidget *set = find (dialog, GTK_TYPE_BUTTON, "_Set");

    g_assert_true (adw_switch_row_get_active (ADW_SWITCH_ROW (automatic)));
    g_assert_true (gtk_widget_get_sensitive (set));

    adw_switch_row_set_active (ADW_SWITCH_ROW (automatic), FALSE);
    g_assert_false (gtk_widget_get_sensitive (set));
    wait_for (find (dialog, GTK_TYPE_LABEL, "Another Example Carrier") != NULL);

    adw_dialog_force_close (ADW_DIALOG (dialog));
}

static void
test_sim_lock (void)
{
    GtkWidget *dialog = open_dialog (cc_wwan_sim_lock_dialog_new (device));
    GtkWidget *lock = find (dialog, ADW_TYPE_SWITCH_ROW, NULL);
    GtkWidget *next = find (dialog, GTK_TYPE_BUTTON, "_Next");

    g_assert_false (adw_switch_row_get_active (ADW_SWITCH_ROW (lock)));
    g_assert_false (gtk_widget_get_sensitive (next));

    adw_switch_row_set_active (ADW_SWITCH_ROW (lock), TRUE);
    g_assert_true (gtk_widget_get_sensitive (next));
    g_signal_emit_by_name (next, "clicked");
    wait_for (find (dialog, GTK_TYPE_ENTRY, NULL) != NULL);
    g_assert_cmpint (gtk_entry_get_input_purpose (GTK_ENTRY (find (dialog, GTK_TYPE_ENTRY, NULL))), ==,
                     GTK_INPUT_PURPOSE_PIN);

    adw_dialog_force_close (ADW_DIALOG (dialog));

    /* opened again, it starts over */
    dialog = open_dialog (cc_wwan_sim_lock_dialog_new (device));
    g_assert_false (adw_switch_row_get_active (ADW_SWITCH_ROW (find (dialog, ADW_TYPE_SWITCH_ROW, NULL))));
    adw_dialog_force_close (ADW_DIALOG (dialog));
}

/* the title goes where the text leaves it no room, and only there */
static void
test_title (void)
{
    GtkSettings *settings = gtk_settings_get_default ();
    GtkWidget *dialog = open_dialog (cc_wwan_mode_dialog_new (device));
    GtkWidget *header = find (dialog, ADW_TYPE_HEADER_BAR, NULL);
    int large;

    wait_for (!adw_header_bar_get_show_title (ADW_HEADER_BAR (header)));
    adw_dialog_force_close (ADW_DIALOG (dialog));

    g_object_get (settings, "gtk-xft-dpi", &large, NULL);
    g_object_set (settings, "gtk-xft-dpi", 96 * PANGO_SCALE, NULL);
    dialog = open_dialog (cc_wwan_mode_dialog_new (device));
    wait_for (find (dialog, GTK_TYPE_LABEL, "Network Mode") != NULL);
    g_assert_true (adw_header_bar_get_show_title (ADW_HEADER_BAR (find (dialog, ADW_TYPE_HEADER_BAR, NULL))));
    adw_dialog_force_close (ADW_DIALOG (dialog));
    g_object_set (settings, "gtk-xft-dpi", large, NULL);
}

int
main (int argc, char **argv)
{
    g_autoptr (GDBusConnection) bus = NULL;
    g_autoptr (MMManager) manager = NULL;
    g_autoptr (NMClient) client = NULL;
    g_autoptr (GError) error = NULL;
    GList *modems;

    gtk_test_init (&argc, &argv, NULL);
    adw_init ();
    g_resources_register (cc_wwan_get_resource ());
    g_object_set (gtk_settings_get_default (), "gtk-font-name", "Sans 11", "gtk-xft-dpi", (int) (96 * 1.5 * PANGO_SCALE),
                  NULL);

    bus = g_bus_get_sync (G_BUS_TYPE_SYSTEM, NULL, &error);
    g_assert_no_error (error);
    manager = mm_manager_new_sync (bus, G_DBUS_OBJECT_MANAGER_CLIENT_FLAGS_NONE, NULL, &error);
    g_assert_no_error (error);
    modems = g_dbus_object_manager_get_objects (G_DBUS_OBJECT_MANAGER (manager));
    g_assert_cmpuint (g_list_length (modems), ==, 1);
    client = nm_client_new (NULL, &error);
    g_assert_no_error (error);
    device = cc_wwan_device_new (MM_OBJECT (modems->data), G_OBJECT (client));

    window = adw_window_new ();
    gtk_window_set_default_size (GTK_WINDOW (window), WIDTH, 780);
    gtk_window_present (GTK_WINDOW (window));
    wait_for (gtk_widget_get_width (window) > 0);

    g_test_add_func ("/wwan-dialogs/mode", test_mode);
    g_test_add_func ("/wwan-dialogs/network", test_network);
    g_test_add_func ("/wwan-dialogs/sim-lock", test_sim_lock);

    g_test_add_func ("/wwan-dialogs/title", test_title);

    return g_test_run ();
}
