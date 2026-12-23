/*
 * The Screen Lock page and the Power panel on a phone and on a computer (see test-screen-page.sh): the short delays and
 * the row for the PIN are for the phone only.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "config.h"

#include <adwaita.h>

#include "panels/common/cc-list-row.h"
#include "panels/common/cc-number-row.h"
#include "panels/power/cc-power-panel.h"
#include "panels/privacy/screen/cc-screen-page.h"
#include "panels/system/users/cc-password-dialog.h"
#include "shell/cc-object-storage.h"

/* the panels register them when they open; from their generated headers, which may not be there yet */
GResource *cc_privacy_get_resource (void);
GResource *cc_system_get_resource (void);

static GtkWidget *window;
static CcScreenPage *page;

/* until CONDITION holds, for 5 s at most */
#define wait_for(condition) \
    G_STMT_START { \
        for (int i = 0; i < 2500 && !(condition); i++) { \
            if (!g_main_context_iteration (NULL, FALSE)) \
                g_usleep (2000); \
        } \
        g_assert_true (condition); \
    } G_STMT_END

static gpointer
child (const char *name)
{
    return gtk_widget_get_template_child (GTK_WIDGET (page), CC_TYPE_SCREEN_PAGE, name);
}

static GtkWidget *
find (GtkWidget *widget, GType type)
{
    if (G_TYPE_CHECK_INSTANCE_TYPE (widget, type))
        return widget;
    for (GtkWidget *c = gtk_widget_get_first_child (widget); c != NULL; c = gtk_widget_get_next_sibling (c)) {
        GtkWidget *found = find (c, type);

        if (found != NULL)
            return found;
    }

    return NULL;
}

static gboolean
is_phone (void)
{
    return g_str_equal (g_getenv ("CHASSIS"), "handset");
}

static void
check_blank_delay (CcNumberRow *row)
{
    g_autoptr (GSettings) session = g_settings_new ("org.gnome.desktop.session");
    guint position;

    if (!is_phone ()) {
        g_assert_false (cc_number_row_has_value (row, 15, NULL));
        g_assert_false (cc_number_row_has_value (row, 30, NULL));
        g_assert_cmpint (cc_number_row_get_value (row, 0), ==, 60);
        return;
    }

    g_assert_cmpint (cc_number_row_get_value (row, 0), ==, 15);
    g_assert_cmpint (cc_number_row_get_value (row, 1), ==, 30);
    g_assert_cmpint (cc_number_row_get_value (row, 2), ==, 60);

    adw_combo_row_set_selected (ADW_COMBO_ROW (row), 0);
    g_assert_cmpuint (g_settings_get_uint (session, "idle-delay"), ==, 15);
    g_settings_set_uint (session, "idle-delay", 30);
    g_assert_true (cc_number_row_has_value (row, 30, &position));
    wait_for (adw_combo_row_get_selected (ADW_COMBO_ROW (row)) == position);
}

static void
test_blank_delay (void)
{
    check_blank_delay (child ("blank_screen_row"));
}

static void
test_power_blank_delay (void)
{
    GtkWidget *panel = g_object_ref_sink (g_object_new (CC_TYPE_POWER_PANEL, NULL));

    check_blank_delay (CC_NUMBER_ROW (gtk_widget_get_template_child (panel, CC_TYPE_POWER_PANEL, "blank_screen_delay_row")));
    g_object_unref (panel);
}

static void
test_password (void)
{
    GtkWidget *group = child ("password_group");
    GtkWidget *dialog;

    if (!is_phone ()) {
        for (int i = 0; i < 150; i++) {
            g_main_context_iteration (NULL, FALSE);
            g_usleep (2000);
        }
        g_assert_false (gtk_widget_get_visible (group));
        return;
    }

    wait_for (gtk_widget_get_visible (group));
    g_signal_emit_by_name (find (group, CC_TYPE_LIST_ROW), "activated");
    wait_for (find (window, CC_TYPE_PASSWORD_DIALOG) != NULL);

    /* the form for the own password, which asks for the current one */
    dialog = find (window, CC_TYPE_PASSWORD_DIALOG);
    g_assert_true (gtk_widget_get_visible (GTK_WIDGET (
        gtk_widget_get_template_child (dialog, CC_TYPE_PASSWORD_DIALOG, "old_password_entry"))));
    g_assert_false (gtk_widget_get_visible (GTK_WIDGET (
        gtk_widget_get_template_child (dialog, CC_TYPE_PASSWORD_DIALOG, "password_on_next_login_group"))));
}

int
main (int argc, char **argv)
{
    g_test_init (&argc, &argv, NULL);
    /* the page warns that there is no Mutter to ask for the monitors */
    g_log_set_always_fatal (G_LOG_FATAL_MASK | G_LOG_LEVEL_CRITICAL);
    adw_init ();
    cc_object_storage_initialize ();
    g_resources_register (cc_privacy_get_resource ());
    g_resources_register (cc_system_get_resource ());

    page = g_object_new (CC_TYPE_SCREEN_PAGE, NULL);
    window = g_object_new (ADW_TYPE_WINDOW, "content", page, "default-width", 360, "default-height", 780, NULL);
    gtk_window_present (GTK_WINDOW (window));

    g_test_add_func ("/screen-page/blank-delay", test_blank_delay);
    g_test_add_func ("/power-panel/blank-delay", test_power_blank_delay);
    g_test_add_func ("/screen-page/password", test_password);

    return g_test_run ();
}
