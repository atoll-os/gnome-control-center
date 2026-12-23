/*
 * Rows in a window as narrow as a phone's, with large text: values are whole, and nothing is wider than the window.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "config.h"

#include <adwaita.h>
#include <glib/gstdio.h>

#include "panels/common/cc-number-row.h"
#include "panels/wellbeing/cc-break-schedule-row.h"
#include "panels/wellbeing/cc-screen-time-statistics-row.h"

/* the panel registers it when it opens; from its generated header, which may not be there yet */
GResource *cc_wellbeing_get_resource (void);

/* 360 px less the margins of a preferences page */
#define ROW_WIDTH 336

/* the mapped label that shows TEXT, or NULL */
static GtkWidget *
find_label (GtkWidget *widget, const char *text)
{
    if (!gtk_widget_get_child_visible (widget) || !gtk_widget_get_visible (widget) || GTK_IS_POPOVER (widget))
        return NULL;
    if (GTK_IS_LABEL (widget) && g_strcmp0 (gtk_label_get_label (GTK_LABEL (widget)), text) == 0)
        return widget;
    for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
        GtkWidget *label = find_label (child, text);

        if (label != NULL)
            return label;
    }

    return NULL;
}

static GtkWidget *
show_row (GtkWidget *row)
{
    GtkWidget *window = gtk_window_new ();
    GtkWidget *scroller = gtk_scrolled_window_new ();
    GtkWidget *list = gtk_list_box_new ();
    gint64 end = g_get_monotonic_time () + 5 * G_USEC_PER_SEC;

    gtk_list_box_append (GTK_LIST_BOX (list), row);
    gtk_widget_set_valign (list, GTK_ALIGN_START);
    gtk_window_set_decorated (GTK_WINDOW (window), FALSE);
    gtk_window_set_default_size (GTK_WINDOW (window), ROW_WIDTH, 900);
    /* as a preferences page: as wide as the window, and scrolled in height */
    gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), list);
    gtk_window_set_child (GTK_WINDOW (window), scroller);
    gtk_window_present (GTK_WINDOW (window));
    while (gtk_widget_get_width (row) == 0 && g_get_monotonic_time () < end)
        g_main_context_iteration (NULL, FALSE);
    g_assert_cmpint (gtk_widget_get_width (row), >, 0);
    g_assert_cmpint (gtk_widget_get_width (row), <=, ROW_WIDTH);

    return window;
}

static void
assert_whole (GtkWidget *row, const char *text)
{
    GtkWidget *label = find_label (row, text);

    g_assert_nonnull (label);
    g_assert_false (pango_layout_is_ellipsized (gtk_label_get_layout (GTK_LABEL (label))));
}

static void
test_number_row (void)
{
    CcNumberRow *row = CC_NUMBER_ROW (cc_number_row_new (CC_NUMBER_VALUE_SECONDS, CC_NUMBER_SORT_ASCENDING));
    GtkWidget *window;

    cc_number_row_add_value (row, 60);
    cc_number_row_add_value (row, 720);
    adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), "Automatic Screen Lock Delay");
    adw_action_row_set_subtitle (ADW_ACTION_ROW (row), "Time from screen blank to screen lock");
    adw_combo_row_set_selected (ADW_COMBO_ROW (row), 1);
    window = show_row (GTK_WIDGET (row));

    assert_whole (GTK_WIDGET (row), "12 minutes");
    adw_combo_row_set_selected (ADW_COMBO_ROW (row), 0);
    assert_whole (GTK_WIDGET (row), "1 minute");

    gtk_window_destroy (GTK_WINDOW (window));
}

static void
test_break_schedule_row (void)
{
    CcBreakScheduleRow *row = cc_break_schedule_row_new ();
    g_autoptr (GListStore) model = g_list_store_new (CC_TYPE_BREAK_SCHEDULE);
    g_autoptr (CcBreakSchedule) schedule = cc_break_schedule_new (5 * 60, 30 * 60);
    GtkWidget *window;

    g_list_store_append (model, schedule);
    adw_combo_row_set_model (ADW_COMBO_ROW (row), G_LIST_MODEL (model));
    adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), "Movement Break Schedule");
    window = show_row (GTK_WIDGET (row));

    assert_whole (GTK_WIDGET (row), "5 minutes / 30 minutes");

    gtk_window_destroy (GTK_WINDOW (window));
}

static void
test_screen_time_row (void)
{
    CcScreenTimeStatisticsRow *row = cc_screen_time_statistics_row_new ();
    g_autoptr (GString) json = g_string_new ("[");
    g_autofree char *path = g_build_filename (g_get_tmp_dir (), "test-narrow-rows-XXXXXX.json", NULL);
    g_autoptr (GFile) history = NULL;
    g_autoptr (GError) error = NULL;
    gint64 now = g_get_real_time () / G_USEC_PER_SEC;
    int fd = g_mkstemp (path);
    int natural_height;
    GDate last_week;

    g_assert_cmpint (g_close (fd, NULL), !=, -1);
    for (int day = 20; day > 0; day--) {
        gint64 start = now - day * 24 * 3600;

        g_string_append_printf (json,
                                "%s{\"oldState\":0,\"newState\":1,\"wallTimeSecs\":%" G_GINT64_FORMAT "},"
                                "{\"oldState\":1,\"newState\":0,\"wallTimeSecs\":%" G_GINT64_FORMAT "}",
                                day == 20 ? "" : ",", start, start + 4 * 3600 + 55 * 60);
    }
    g_string_append_c (json, ']');
    g_file_set_contents (path, json->str, -1, &error);
    g_assert_no_error (error);
    history = g_file_new_for_path (path);
    cc_screen_time_statistics_row_set_history_file (row, history);
    /* a week that is over, for a total of more than nine hours */
    g_date_set_time_t (&last_week, now - 7 * 24 * 3600);
    cc_screen_time_statistics_row_set_selected_date (row, &last_week);

    show_row (GTK_WIDGET (row));
    gtk_widget_measure (GTK_WIDGET (row), GTK_ORIENTATION_VERTICAL, gtk_widget_get_width (GTK_WIDGET (row)), NULL,
                        &natural_height, NULL, NULL);
    g_assert_nonnull (find_label (GTK_WIDGET (row), "34h 25m"));
    /* no empty space under the chart */
    g_assert_cmpint (gtk_widget_get_height (GTK_WIDGET (row)), <=, natural_height);

    /* the window stays: a CcBarChart with data has a critical warning of its own when it is destroyed */
    g_unlink (path);
}

int
main (int argc, char **argv)
{
    g_autoptr (GtkCssProvider) style = NULL;

    gtk_test_init (&argc, &argv, NULL);
    style = gtk_css_provider_new ();
    adw_init ();
    gtk_css_provider_load_from_path (style, TEST_TOPSRCDIR "/shell/style.css");
    gtk_style_context_add_provider_for_display (gdk_display_get_default (), GTK_STYLE_PROVIDER (style),
                                                GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_resources_register (cc_wellbeing_get_resource ());
    /* the size GNOME uses, at 150 % */
    g_object_set (gtk_settings_get_default (), "gtk-font-name", "Sans 11", "gtk-xft-dpi", (int) (96 * 1.5 * PANGO_SCALE),
                  NULL);

    g_test_add_func ("/narrow-rows/number", test_number_row);
    g_test_add_func ("/narrow-rows/break-schedule", test_break_schedule_row);
    g_test_add_func ("/narrow-rows/screen-time", test_screen_time_row);

    return g_test_run ();
}
