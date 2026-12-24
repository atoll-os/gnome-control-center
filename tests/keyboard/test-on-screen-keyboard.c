/*
 * The Keyboard panel's switches for the on-screen keyboard (see test-on-screen-keyboard.sh): each is there where the
 * shell's schema has its key, and writes it; the auto-correction can be used while the word suggestions are on.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "config.h"

#include <adwaita.h>

#include "panels/keyboard/cc-keyboard-panel.h"

#define SCHEMA "org.gnome.shell.extensions.atoll"

static const struct {
    const char *row;
    const char *key;
} switches[] = {
    { "word_suggestions_row", "word-suggestions" },
    { "autocorrect_row", "autocorrect" },
    { "double_space_period_row", "double-space-period" },
};

static GtkWidget *panel;

static gpointer
child (const char *name)
{
    return gtk_widget_get_template_child (panel, CC_TYPE_KEYBOARD_PANEL, name);
}

static gboolean
keys_are (const char *which)
{
    return g_str_equal (g_getenv ("ON_SCREEN_KEYBOARD_KEYS"), which);
}

static void
test_visible (void)
{
    g_assert_cmpint (gtk_widget_get_visible (child ("on_screen_keyboard_group")), ==, !keys_are ("none"));
    g_assert_cmpint (gtk_widget_get_visible (child ("word_suggestions_row")), ==, !keys_are ("none"));
    g_assert_cmpint (gtk_widget_get_visible (child ("autocorrect_row")), ==, keys_are ("all"));
    g_assert_cmpint (gtk_widget_get_visible (child ("double_space_period_row")), ==, keys_are ("all"));
}

static void
test_write (void)
{
    g_autoptr (GSettings) shell = NULL;

    if (!keys_are ("all")) {
        g_test_skip ("not all keys to write");
        return;
    }

    shell = g_settings_new (SCHEMA);
    for (guint i = 0; i < G_N_ELEMENTS (switches); i++) {
        AdwSwitchRow *row = child (switches[i].row);

        g_assert_true (adw_switch_row_get_active (row));
        adw_switch_row_set_active (row, FALSE);
        for (guint j = 0; j < G_N_ELEMENTS (switches); j++)
            g_assert_cmpint (g_settings_get_boolean (shell, switches[j].key), ==, i != j);
        g_settings_set_boolean (shell, switches[i].key, TRUE);
        g_assert_true (adw_switch_row_get_active (row));
    }
}

static void
test_autocorrect_needs_suggestions (void)
{
    g_autoptr (GSettings) shell = NULL;
    AdwSwitchRow *suggestions = child ("word_suggestions_row");
    GtkWidget *autocorrect = child ("autocorrect_row");
    GtkWidget *period = child ("double_space_period_row");

    if (!keys_are ("all")) {
        g_test_skip ("no auto-correction");
        return;
    }

    shell = g_settings_new (SCHEMA);
    g_assert_true (gtk_widget_get_sensitive (autocorrect));

    adw_switch_row_set_active (suggestions, FALSE);
    g_assert_false (gtk_widget_get_sensitive (autocorrect));
    /* its own choice is kept, and the full stop needs no suggestions */
    g_assert_true (g_settings_get_boolean (shell, "autocorrect"));
    g_assert_true (gtk_widget_get_sensitive (period));

    adw_switch_row_set_active (suggestions, TRUE);
    g_assert_true (gtk_widget_get_sensitive (autocorrect));
}

int
main (int argc, char **argv)
{
    g_test_init (&argc, &argv, NULL);
    adw_init ();

    if (keys_are ("none")) {
        g_autoptr (GSettingsSchema) schema =
            g_settings_schema_source_lookup (g_settings_schema_source_get_default (), SCHEMA, TRUE);

        if (schema != NULL) {
            g_print ("Atoll's schema is installed here: skipped\n");
            return 77;
        }
    }

    panel = g_object_ref_sink (g_object_new (CC_TYPE_KEYBOARD_PANEL, NULL));

    g_test_add_func ("/on-screen-keyboard/visible", test_visible);
    g_test_add_func ("/on-screen-keyboard/write", test_write);
    g_test_add_func ("/on-screen-keyboard/autocorrect", test_autocorrect_needs_suggestions);

    return g_test_run ();
}
