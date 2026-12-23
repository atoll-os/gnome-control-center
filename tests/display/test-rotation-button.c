/*
 * The switch for the shell's rotation button (see test-rotation-button.sh): it is there for the built-in display of a
 * device that knows how it is held, where the shell has the key, and can be used while Auto Rotate is off.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "config.h"

#include <adwaita.h>

#include "panels/display/cc-display-config-manager.h"
#include "panels/display/cc-display-settings.h"

/* the panel registers it when it opens; from its generated header, which may not be there yet */
GResource *cc_display_get_resource (void);

static CcDisplaySettings *settings;
static CcDisplayMonitor *builtin, *external;

static void
spin (guint ms)
{
    gint64 end = g_get_monotonic_time () + ms * 1000;

    while (g_get_monotonic_time () < end) {
        if (!g_main_context_iteration (NULL, FALSE))
            g_usleep (2000);
    }
}

/* until CONDITION holds, for 5 s at most */
#define wait_for(condition) \
    G_STMT_START { \
        for (int i = 0; i < 250 && !(condition); i++) \
            spin (20); \
        g_assert_true (condition); \
    } G_STMT_END

static gpointer
child (const char *name)
{
    return gtk_widget_get_template_child (GTK_WIDGET (settings), CC_TYPE_DISPLAY_SETTINGS, name);
}

/* whether the row is there for OUTPUT, once the settings show it */
static gboolean
shown (CcDisplayMonitor *output, gboolean has_accelerometer)
{
    cc_display_settings_set_has_accelerometer (settings, has_accelerometer);
    cc_display_settings_set_selected_output (settings, output);
    spin (100);
    g_assert_true (gtk_widget_get_visible (child ("resolution_row")));

    return gtk_widget_get_visible (child ("suggest_rotation_row"));
}

static gboolean
has_key (void)
{
    return g_str_equal (g_getenv ("ROTATION_KEY"), "with-key");
}

static void
test_visible (void)
{
    g_assert_cmpint (shown (builtin, TRUE), ==, has_key ());
    g_assert_false (shown (builtin, FALSE));
    g_assert_false (shown (external, TRUE));
}

static void
test_switch (void)
{
    g_autoptr (GSettings) shell = NULL;
    AdwSwitchRow *button = child ("suggest_rotation_row");
    AdwSwitchRow *rotate = child ("auto_orientation_row");

    if (!has_key ()) {
        g_test_skip ("no key to write");
        return;
    }

    shell = g_settings_new ("org.gnome.shell.extensions.atoll");
    g_assert_true (shown (builtin, TRUE));

    adw_switch_row_set_active (rotate, TRUE);
    g_assert_false (gtk_widget_get_sensitive (GTK_WIDGET (button)));
    adw_switch_row_set_active (rotate, FALSE);
    g_assert_true (gtk_widget_get_sensitive (GTK_WIDGET (button)));

    g_assert_true (adw_switch_row_get_active (button));
    adw_switch_row_set_active (button, FALSE);
    g_assert_false (g_settings_get_boolean (shell, "suggest-rotation"));
    g_settings_set_boolean (shell, "suggest-rotation", TRUE);
    wait_for (adw_switch_row_get_active (button));
}

int
main (int argc, char **argv)
{
    g_autoptr (CcDisplayConfigManager) manager = NULL;
    g_autoptr (CcDisplayConfig) config = NULL;
    GtkWidget *window;

    g_test_init (&argc, &argv, NULL);
    adw_init ();
    g_resources_register (cc_display_get_resource ());

    manager = cc_display_config_manager_new ();
    wait_for ((config = cc_display_config_manager_get_current (manager)) != NULL);
    for (GList *l = cc_display_config_get_monitors (config); l != NULL; l = l->next) {
        if (cc_display_monitor_is_builtin (l->data))
            builtin = l->data;
        else
            external = l->data;
    }
    g_assert_nonnull (builtin);
    g_assert_nonnull (external);

    settings = cc_display_settings_new (NULL);
    cc_display_settings_set_config (settings, config);
    window = g_object_new (GTK_TYPE_WINDOW, "child", settings, "default-width", 360, NULL);
    gtk_window_present (GTK_WINDOW (window));

    g_test_add_func ("/rotation-button/visible", test_visible);
    g_test_add_func ("/rotation-button/switch", test_switch);

    return g_test_run ();
}
