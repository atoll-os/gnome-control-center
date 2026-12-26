/*
 * Sheets with a button on each side of the title, in a window as narrow as a phone's: with large text the title goes and
 * the buttons and the content fit, with normal text it stays.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "config.h"

#include <adwaita.h>
#ifdef HAVE_PRIEL
#include <priel.h>
#endif

#include "panels/common/cc-language-chooser.h"
#include "panels/common/cc-list-row-info-button.h"
#include "panels/keyboard/cc-input-chooser.h"
#include "panels/network/cc-wifi-hotspot-dialog.h"
#include "panels/system/region/cc-format-chooser.h"
#include "panels/system/users/cc-add-user-dialog.h"
#include "panels/system/users/cc-enterprise-login-dialog.h"
#include "panels/system/users/cc-password-dialog.h"

#define WIDTH 360

/* the panels register them when they open; from their generated headers, which may not be there yet */
GResource *cc_common_get_resource (void);
GResource *cc_keyboard_get_resource (void);
GResource *cc_network_get_resource (void);
GResource *cc_system_get_resource (void);

static GtkWidget *window;

static void
spin (guint ms)
{
    gint64 end = g_get_monotonic_time () + ms * 1000;

    while (g_get_monotonic_time () < end) {
        if (!g_main_context_iteration (NULL, FALSE))
            g_usleep (2000);
    }
}

/* the labels of the buttons in German, as they are longer than the English ones */
static void
use_long_labels (GtkWidget *widget)
{
    static const char *const labels[][2] = {
        { "_Cancel", "_Abbrechen" }, { "_Add", "_Hinzufügen" },    { "_Select", "Au_swählen" },
        { "Ch_ange", "Ä_ndern" },    { "_Turn On", "_Einschalten" },
    };

    if (GTK_IS_BUTTON (widget)) {
        for (guint i = 0; i < G_N_ELEMENTS (labels); i++) {
            if (g_strcmp0 (gtk_button_get_label (GTK_BUTTON (widget)), labels[i][0]) == 0)
                gtk_button_set_label (GTK_BUTTON (widget), labels[i][1]);
        }
        return;
    }
    for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child))
        use_long_labels (child);
}

/* the header bar of the page that shows */
static GtkWidget *
find_header (GtkWidget *widget)
{
    if (ADW_IS_HEADER_BAR (widget) && gtk_widget_get_mapped (widget))
        return widget;
    for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
        GtkWidget *found = find_header (child);

        if (found != NULL)
            return found;
    }

    return NULL;
}

static void
test_sheet (gconstpointer data)
{
    GType type = GPOINTER_TO_SIZE (data);

    for (int large = 0; large < 2; large++) {
        AdwDialog *dialog;
        GtkWidget *header;
        int minimum;

        g_object_set (gtk_settings_get_default (), "gtk-xft-dpi", (int) (96 * (large ? 1.5 : 1) * PANGO_SCALE), NULL);
        dialog = g_object_new (type, NULL);
        /* as in the narrow window of Settings: the buttons take more room with it */
        gtk_widget_add_css_class (GTK_WIDGET (dialog), "priel-touch");
        use_long_labels (adw_dialog_get_child (dialog));
        adw_dialog_present (dialog, window);
        spin (300);

        header = find_header (adw_dialog_get_child (dialog));
        g_assert_nonnull (header);
        g_assert_cmpint (adw_header_bar_get_show_title (ADW_HEADER_BAR (header)), ==, !large);
        gtk_widget_measure (header, GTK_ORIENTATION_HORIZONTAL, -1, &minimum, NULL, NULL, NULL);
        g_assert_cmpint (minimum, <=, WIDTH);

        adw_dialog_force_close (dialog);
        spin (50);
    }
}

int
main (int argc, char **argv)
{
    const GType types[] = {
        CC_TYPE_ADD_USER_DIALOG, CC_TYPE_ENTERPRISE_LOGIN_DIALOG, CC_TYPE_FORMAT_CHOOSER,      CC_TYPE_INPUT_CHOOSER,
        CC_TYPE_LANGUAGE_CHOOSER, CC_TYPE_PASSWORD_DIALOG,        CC_TYPE_WIFI_HOTSPOT_DIALOG,
    };

    gtk_test_init (&argc, &argv, NULL);
    /* they warn that the services they ask are not here */
    g_log_set_always_fatal (G_LOG_FATAL_MASK | G_LOG_LEVEL_CRITICAL);
    adw_init ();
#ifdef HAVE_PRIEL
    priel_init ();
#endif
    g_resources_register (cc_common_get_resource ());
    g_resources_register (cc_keyboard_get_resource ());
    g_resources_register (cc_network_get_resource ());
    g_resources_register (cc_system_get_resource ());
    /* a type the panels have used by the time the sheets open */
    g_type_ensure (CC_TYPE_LIST_ROW_INFO_BUTTON);
    g_object_set (gtk_settings_get_default (), "gtk-font-name", "Sans 11", "gtk-enable-animations", FALSE, NULL);

    window = adw_window_new ();
    gtk_window_set_default_size (GTK_WINDOW (window), WIDTH, 780);
    gtk_window_present (GTK_WINDOW (window));
    spin (100);

    for (guint i = 0; i < G_N_ELEMENTS (types); i++) {
        g_autofree char *path = g_strconcat ("/sheet-titles/", g_type_name (types[i]), NULL);

        g_test_add_data_func (path, GSIZE_TO_POINTER (types[i]), test_sheet);
    }

    return g_test_run ();
}
