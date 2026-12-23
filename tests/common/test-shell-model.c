/*
 * Which panels the main list has on which kind of device.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of the
 * License, or (at your option) any later version.
 */

#include "config.h"

#include <gio/gdesktopappinfo.h>

#include "shell/cc-shell-model.h"

static CcShellModel *
new_model (const char *const *ids)
{
    CcShellModel *model = cc_shell_model_new ();

    for (guint i = 0; ids[i] != NULL; i++) {
        g_autoptr (GKeyFile) file = g_key_file_new ();
        g_autoptr (GDesktopAppInfo) app = NULL;

        g_key_file_set_string (file, "Desktop Entry", "Type", "Application");
        g_key_file_set_string (file, "Desktop Entry", "Name", ids[i]);
        g_key_file_set_string (file, "Desktop Entry", "Comment", ids[i]);
        g_key_file_set_string (file, "Desktop Entry", "Icon", ids[i]);
        g_key_file_set_string (file, "Desktop Entry", "Exec", "true");
        app = g_desktop_app_info_new_from_keyfile (file);
        g_assert_nonnull (app);
        cc_shell_model_add_item (model, CC_CATEGORY_DEVICES, G_APP_INFO (app), ids[i]);
    }

    return model;
}

static CcPanelVisibility
visibility (CcShellModel *model, const char *id)
{
    GtkTreeIter iter;

    for (gboolean valid = gtk_tree_model_get_iter_first (GTK_TREE_MODEL (model), &iter); valid;
         valid = gtk_tree_model_iter_next (GTK_TREE_MODEL (model), &iter)) {
        g_autofree char *found = NULL;
        CcPanelVisibility value;

        gtk_tree_model_get (GTK_TREE_MODEL (model), &iter, COL_ID, &found, COL_VISIBILITY, &value, -1);
        if (g_str_equal (found, id))
            return value;
    }
    g_assert_not_reached ();
}

static void
test_phone (void)
{
    const char *const ids[] = { "color", "multitasking", "sound", NULL };
    g_autoptr (CcShellModel) model = new_model (ids);

    cc_shell_model_set_chassis_type (model, "handset");
    g_assert_cmpint (visibility (model, "color"), ==, CC_PANEL_VISIBLE_IN_SEARCH);
    g_assert_cmpint (visibility (model, "multitasking"), ==, CC_PANEL_VISIBLE_IN_SEARCH);
    g_assert_cmpint (visibility (model, "sound"), ==, CC_PANEL_VISIBLE);
}

static void
test_others (void)
{
    const char *const ids[] = { "color", "multitasking", "sound", NULL };
    const char *const types[] = { "desktop", "laptop", "tablet", "", NULL };

    for (guint i = 0; i < G_N_ELEMENTS (types); i++) {
        g_autoptr (CcShellModel) model = new_model (ids);

        cc_shell_model_set_chassis_type (model, types[i]);
        for (guint j = 0; ids[j] != NULL; j++)
            g_assert_cmpint (visibility (model, ids[j]), ==, CC_PANEL_VISIBLE);
    }
}

/* a panel that was not built is no error */
static void
test_not_built (void)
{
    const char *const ids[] = { "sound", NULL };
    g_autoptr (CcShellModel) model = new_model (ids);

    cc_shell_model_set_chassis_type (model, "handset");
    g_assert_cmpint (visibility (model, "sound"), ==, CC_PANEL_VISIBLE);
}

int
main (int argc, char **argv)
{
    g_test_init (&argc, &argv, NULL);

    g_test_add_func ("/shell-model/phone", test_phone);
    g_test_add_func ("/shell-model/others", test_others);
    g_test_add_func ("/shell-model/not-built", test_not_built);

    return g_test_run ();
}
