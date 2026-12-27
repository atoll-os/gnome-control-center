/*
 * The page for the alerts of the mobile network (see test-alerts-page.sh): it is offered where cellbroadcastd is, and
 * its switches write the keys cellbroadcastd reads. An empty filter shows every alert there, so "all off" is not empty.
 *
 * Copyright (C) 2026 The Atoll authors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "config.h"

#include <adwaita.h>

#include "panels/notifications/cc-alerts-page.h"
#include "panels/notifications/cc-notifications-panel.h"

static const struct {
    const char *row;
    const char *nick;
} levels[] = {
    { "extreme_row", "extreme" }, { "severe_row", "severe" }, { "public_safety_row", "public-safety" },
    { "amber_row", "amber" },     { "test_row", "test" },
};

static GtkWidget *page;
static GSettings *settings;

static gboolean
has_daemon (void)
{
    return g_str_equal (g_getenv ("ALERTS_PAGE_DAEMON"), "daemon");
}

static gpointer
child (const char *name)
{
    return gtk_widget_get_template_child (page, CC_TYPE_ALERTS_PAGE, name);
}

static void
assert_filter (const char *expected)
{
    g_auto (GStrv) filter = g_settings_get_strv (settings, "send-notifications-filter");
    g_autofree char *joined = g_strjoinv (" ", filter);

    g_assert_cmpstr (joined, ==, expected);
}

static void
set_up (void)
{
    settings = g_settings_new ("org.freedesktop.cbd");
    page = g_object_ref_sink (GTK_WIDGET (cc_alerts_page_new ()));
}

static void
tear_down (void)
{
    g_settings_reset (settings, "send-notifications");
    g_settings_reset (settings, "send-notifications-filter");
    g_clear_object (&page);
    g_clear_object (&settings);
}

static void
test_offered (void)
{
    g_autoptr (GtkWidget) panel = g_object_ref_sink (g_object_new (CC_TYPE_NOTIFICATIONS_PANEL, NULL));
    GtkWidget *row = GTK_WIDGET (gtk_widget_get_template_child (panel, CC_TYPE_NOTIFICATIONS_PANEL, "alerts_row"));

    g_assert_cmpint (gtk_widget_get_visible (row), ==, has_daemon ());
}

/* The levels can be changed while alerts are shown at all */
static void
test_show (void)
{
    set_up ();
    g_assert_false (adw_switch_row_get_active (child ("show_row")));
    g_assert_false (gtk_widget_is_sensitive (child ("extreme_row")));
    adw_switch_row_set_active (child ("show_row"), TRUE);
    g_assert_true (g_settings_get_boolean (settings, "send-notifications"));
    g_assert_true (gtk_widget_is_sensitive (child ("extreme_row")));
    /* nothing is chosen by that */
    assert_filter ("");
    tear_down ();
}

static void
test_levels (void)
{
    set_up ();
    for (guint i = 0; i < G_N_ELEMENTS (levels); i++)
        g_assert_true (adw_switch_row_get_active (child (levels[i].row)));

    adw_switch_row_set_active (child ("test_row"), FALSE);
    assert_filter ("presidential extreme severe public-safety amber");
    adw_switch_row_set_active (child ("extreme_row"), FALSE);
    assert_filter ("presidential severe public-safety amber");
    adw_switch_row_set_active (child ("test_row"), TRUE);
    assert_filter ("presidential severe public-safety amber test");

    for (guint i = 0; i < G_N_ELEMENTS (levels); i++)
        adw_switch_row_set_active (child (levels[i].row), FALSE);
    assert_filter ("presidential");
    tear_down ();
}

/* Changed by somebody else: the switches follow and write nothing */
static void
test_follows (void)
{
    const char *filter[] = { "severe", "test", NULL };

    set_up ();
    g_settings_set_strv (settings, "send-notifications-filter", filter);
    for (guint i = 0; i < G_N_ELEMENTS (levels); i++)
        g_assert_cmpint (adw_switch_row_get_active (child (levels[i].row)), ==,
                         g_strv_contains (filter, levels[i].nick));
    assert_filter ("severe test");
    tear_down ();
}

int
main (int argc, char **argv)
{
    g_test_init (&argc, &argv, NULL);
    adw_init ();

    if (!has_daemon () && cc_alerts_page_is_supported ()) {
        g_print ("cellbroadcastd is installed here: skipped\n");
        return 77;
    }

    g_test_add_func ("/alerts-page/offered", test_offered);
    if (has_daemon ()) {
        g_test_add_func ("/alerts-page/show", test_show);
        g_test_add_func ("/alerts-page/levels", test_levels);
        g_test_add_func ("/alerts-page/follows", test_follows);
    }

    return g_test_run ();
}
