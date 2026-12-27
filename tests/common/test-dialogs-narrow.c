/*
 * The dialogs that were windows of their own (the printers' and the mouse test) and the window for global shortcuts:
 * they fit a phone, upright and on its side, with large text and long labels; their buttons are large enough for a
 * finger; and closing them in each of the ways gives one answer, once.
 *
 * Copyright The Atoll authors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "config.h"

#include <adwaita.h>
#include <glib/gstdio.h>
#include <unistd.h>
#ifdef HAVE_PRIEL
#include <priel.h>
#endif

#include "global-shortcuts-provider/cc-global-shortcut-dialog.h"
#include "panels/common/cc-ui-util.h"
#include "panels/mouse/cc-mouse-test.h"
#include "panels/printers/pp-new-printer-dialog.h"
#include "panels/printers/pp-options-dialog.h"
#include "panels/printers/pp-ppd-selection-dialog.h"
#include "panels/printers/pp-print-device.h"
#include "panels/printers/pp-utils.h"

#define SHORT 360
#define LONG 780

/* the panels register them when they open; from their generated headers, which may not be there yet */
GResource *cc_common_get_resource (void);
GResource *cc_mouse_get_resource (void);
GResource *cc_printers_get_resource (void);

static int answers;
static int last_answer;

static void
spin (guint ms)
{
    gint64 end = g_get_monotonic_time () + ms * 1000;

    while (g_get_monotonic_time () < end) {
        if (!g_main_context_iteration (NULL, FALSE))
            g_usleep (2000);
    }
}

static void
set_large_text (gboolean large)
{
    g_object_set (gtk_settings_get_default (), "gtk-xft-dpi", (int) (96 * (large ? 1.5 : 1) * PANGO_SCALE), NULL);
}

/* The labels in German, as they are longer than the English ones */
static void
use_long_labels (GtkWidget *widget)
{
    static const char *const labels[][2] = {
        { "_Cancel", "_Abbrechen" },  { "_Add", "_Hinzufügen" },      { "_Select", "Au_swählen" },
        { "_Unlock", "_Entsperren" }, { "_Test Page", "_Testseite" },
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

/* A mapped widget of the type; a button with the label, if there is one */
static GtkWidget *
find (GtkWidget *widget, GType type, const char *label)
{
    if (G_TYPE_CHECK_INSTANCE_TYPE (widget, type) && gtk_widget_get_mapped (widget)
        && (label == NULL || g_strcmp0 (gtk_button_get_label (GTK_BUTTON (widget)), label) == 0))
        return widget;
    for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
        GtkWidget *found = find (child, type, label);

        if (found != NULL)
            return found;
    }

    return NULL;
}

static GtkWidget *
find_header_button (GtkWidget *widget)
{
    if (ADW_IS_VIEW_SWITCHER (widget) || !gtk_widget_get_mapped (widget))
        return NULL;
    if (GTK_IS_BUTTON (widget))
        return widget;
    for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
        GtkWidget *found = find_header_button (child);

        if (found != NULL)
            return found;
    }

    return NULL;
}

/* Without a widget of its own for it the header bar has the title in a label */
static GtkWidget *
header_title (GtkWidget *widget)
{
    if (GTK_IS_BUTTON (widget) || !gtk_widget_get_mapped (widget))
        return NULL;
    if (GTK_IS_LABEL (widget) && gtk_widget_has_css_class (widget, "title"))
        return gtk_widget_get_ancestor (widget, ADW_TYPE_HEADER_BAR) != NULL ? widget : NULL;
    for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
        GtkWidget *found = header_title (child);

        if (found != NULL)
            return found;
    }

    return NULL;
}

/* How far from the middle of the widget, up or down, a finger still hits it */
static int
reach (GtkWidget *window, GtkWidget *widget)
{
    graphene_point_t middle;
    int y = 0;

    g_assert_true (gtk_widget_compute_point (
        widget, window,
        &GRAPHENE_POINT_INIT (gtk_widget_get_width (widget) / 2.0f, gtk_widget_get_height (widget) / 2.0f), &middle));
    for (; y < 60; y++) {
        for (int side = -1; side <= 1; side += 2) {
            GtkWidget *hit = gtk_widget_pick (window, middle.x, middle.y + side * y, GTK_PICK_DEFAULT);

            if (hit == NULL || (hit != widget && !gtk_widget_is_ancestor (hit, widget)))
                return y;
        }
    }

    return y;
}

static void
dialogs_changed_cb (GListModel *dialogs, guint position, guint removed, guint added, GtkWidget *content)
{
    cc_util_update_touch_dialogs (content, dialogs);
}

/* A window with content that has the class for a finger, as Settings has */
static GtkWidget *
new_window (int width, int height)
{
    GtkWidget *window = adw_window_new ();
    GtkWidget *content = adw_bin_new ();
    GListModel *dialogs = adw_window_get_dialogs (ADW_WINDOW (window));

    gtk_widget_add_css_class (content, "priel-touch");
    adw_window_set_content (ADW_WINDOW (window), content);
    g_signal_connect_object (dialogs, "items-changed", G_CALLBACK (dialogs_changed_cb), content, 0);
    g_object_set_data_full (G_OBJECT (window), "dialogs", dialogs, g_object_unref);
    gtk_window_set_default_size (GTK_WINDOW (window), width, height);
    gtk_window_present (GTK_WINDOW (window));
    spin (150);

    return window;
}

static void
answer_cb (AdwDialog *dialog, gint response_id, gpointer user_data)
{
    answers++;
    last_answer = response_id;
    /* the callers do the same */
    adw_dialog_force_close (dialog);
}

/* What the server would say about an invented printer; the options ask for it */
void __wrap_get_ipp_attributes_async (const gchar *, gchar **, GIACallback, gpointer);
void __wrap_get_named_dest_async (const gchar *, GNDCallback, gpointer);
void __wrap_printer_get_ppd_async (const gchar *, const gchar *, gint, PGPCallback, gpointer);

void
__wrap_get_ipp_attributes_async (const gchar *printer_name, gchar **names, GIACallback callback, gpointer user_data)
{
    callback (NULL, user_data);
}

void
__wrap_get_named_dest_async (const gchar *printer_name, GNDCallback callback, gpointer user_data)
{
    cups_dest_t *dest = NULL;

    cupsAddDest (printer_name, NULL, 0, &dest);
    callback (dest, user_data);
}

void
__wrap_printer_get_ppd_async (const gchar *printer_name, const gchar *host_name, gint port, PGPCallback callback,
                              gpointer user_data)
{
    static const char ppd[] =
        "*PPD-Adobe: \"4.3\"\n*FormatVersion: \"4.3\"\n*FileVersion: \"1.0\"\n*LanguageVersion: English\n"
        "*LanguageEncoding: ISOLatin1\n*PCFileName: \"HARBOUR.PPD\"\n*Manufacturer: \"Harbour\"\n"
        "*Product: \"(Harbour)\"\n*ModelName: \"Harbour Laser\"\n*ShortNickName: \"Harbour Laser\"\n"
        "*NickName: \"Harbour Laser\"\n*PSVersion: \"(3010.000) 0\"\n*LanguageLevel: \"3\"\n"
        "*OpenGroup: Paper/Paper\n*OpenUI *InputSlot/Paper Source: PickOne\n*DefaultInputSlot: Upper\n"
        "*InputSlot Upper/Upper or multi-purpose tray with manual feed: \"\"\n"
        "*InputSlot Lower/Lower tray: \"\"\n*CloseUI: *InputSlot\n*CloseGroup: Paper\n"
        "*OpenGroup: InstallableOptions/Options Installed\n*OpenUI *Option1/Automatic Duplexing Unit: Boolean\n"
        "*DefaultOption1: False\n*Option1 True/Installed: \"\"\n*Option1 False/Not Installed: \"\"\n"
        "*CloseUI: *Option1\n*CloseGroup: InstallableOptions\n";
    g_autofree char *filename = g_build_filename (g_get_tmp_dir (), "test-dialogs-XXXXXX", NULL);
    int file = g_mkstemp (filename);

    /* the caller deletes it */
    g_assert_cmpint (write (file, ppd, sizeof (ppd) - 1), ==, sizeof (ppd) - 1);
    close (file);
    callback (filename, user_data);
}

static AdwDialog *
new_driver_dialog (void)
{
    PPDName name = { (char *) "drv:///sample.drv/laser.ppd", (char *) "Harbour Laser 5000 Series PCL 6 (recommended)",
                     0 };
    PPDName *names[] = { &name };
    PPDManufacturerItem manufacturer = { (char *) "harbour", (char *) "Harbour", names, 1 };
    PPDManufacturerItem *manufacturers[] = { &manufacturer };
    PPDList list = { manufacturers, 1 };

    return ADW_DIALOG (pp_ppd_selection_dialog_new (&list, "Harbour", answer_cb, NULL));
}

/* With a printer in the list that needs a driver, or none */
static AdwDialog *
new_printer_dialog (gboolean needs_driver)
{
    AdwDialog *dialog = ADW_DIALOG (pp_new_printer_dialog_new (NULL, answer_cb, NULL));
    PpPrintDevice *device =
        g_object_new (PP_TYPE_PRINT_DEVICE, "device-name", "harbour", "display-name", "Harbour Laser 5000",
                      "device-uri", "socket://harbour.example", "acquisition-method",
                      needs_driver ? ACQUISITION_METHOD_JETDIRECT : ACQUISITION_METHOD_REMOTE_CUPS_SERVER, NULL);

    g_object_set_data_full (G_OBJECT (dialog), "device", device, g_object_unref);

    return dialog;
}

/* Its list is filled as it is when a printer was found, without a network */
static void
select_printer (AdwDialog *dialog)
{
    GtkWidget *tree;
    GtkTreeModel *model;
    GtkTreeIter iter;
    GtkTreePath *path = gtk_tree_path_new_first ();

    /* the page with the list */
    tree = GTK_WIDGET (
        gtk_widget_get_template_child (GTK_WIDGET (dialog), PP_TYPE_NEW_PRINTER_DIALOG, "devices_treeview"));
    gtk_stack_set_visible_child_name (
        GTK_STACK (gtk_widget_get_template_child (GTK_WIDGET (dialog), PP_TYPE_NEW_PRINTER_DIALOG, "stack")),
        "standard-page");
    model = gtk_tree_model_filter_get_model (GTK_TREE_MODEL_FILTER (gtk_tree_view_get_model (GTK_TREE_VIEW (tree))));
    gtk_list_store_clear (GTK_LIST_STORE (model));
    gtk_list_store_insert_with_values (GTK_LIST_STORE (model), &iter, -1, 1, "harbour", 2, "Harbour Laser 5000", 3,
                                       "Location: The room behind the harbour office", 5, TRUE, 6,
                                       g_object_get_data (G_OBJECT (dialog), "device"), -1);
    gtk_tree_selection_select_path (gtk_tree_view_get_selection (GTK_TREE_VIEW (tree)), path);
    gtk_tree_path_free (path);
    spin (50);
}

static AdwDialog *
new_dialog (const char *name)
{
    if (g_str_equal (name, "add-printer"))
        return new_printer_dialog (TRUE);
    if (g_str_equal (name, "driver"))
        return new_driver_dialog ();
    if (g_str_equal (name, "options"))
        return ADW_DIALOG (pp_options_dialog_new ((char *) "Harbour-Laser-5000-in-the-office", TRUE));
    return cc_mouse_test_new ();
}

/* Nothing of the dialog needs more room than there is */
static void
assert_fits (GtkWidget *dialog, int width, int height)
{
    GtkWidget *content = adw_dialog_get_child (ADW_DIALOG (dialog));
    int minimum_width, minimum_height, height_alone;

    gtk_widget_measure (content, GTK_ORIENTATION_HORIZONTAL, -1, &minimum_width, NULL, NULL, NULL);
    gtk_widget_measure (content, GTK_ORIENTATION_VERTICAL, MIN (width, gtk_widget_get_width (content)), &minimum_height,
                        NULL, NULL, NULL);
    g_test_message ("%s needs %dx%d of %dx%d", G_OBJECT_TYPE_NAME (dialog), minimum_width, minimum_height, width,
                    height);
    g_assert_cmpint (minimum_width, <=, width);
    g_assert_cmpint (minimum_height, <=, height);

    /* AdwDialog asks for the height without telling the width, and cuts off
     * what is too high then */
    gtk_widget_measure (content, GTK_ORIENTATION_VERTICAL, -1, &height_alone, NULL, NULL, NULL);
    g_test_message ("%s is %d high without a width", G_OBJECT_TYPE_NAME (dialog), height_alone);
    g_assert_cmpint (height_alone, <=, gtk_widget_get_height (dialog));
}

static void
test_fits (gconstpointer data)
{
    for (int i = 0; i < 4; i++) {
        gboolean upright = i % 2 == 0;
        /* the bar at the top of the screen, and the frame where nothing composites */
        int width = upright ? SHORT : LONG, height = (upright ? LONG : SHORT) - 32;
        GtkWidget *window;
        AdwDialog *dialog;

        set_large_text (i >= 2);
        window = new_window (width, height);
        dialog = new_dialog (data);
        use_long_labels (adw_dialog_get_child (dialog));
        adw_dialog_present (dialog, window);
        spin (250);

        /* inside of the window, not one of its own */
        g_assert_true (gtk_widget_get_root (GTK_WIDGET (dialog)) == GTK_ROOT (window));
        assert_fits (GTK_WIDGET (dialog), width, height);
        /* the title goes where it would be cut to a few letters */
        if (!g_str_equal (data, "mouse"))
            g_assert_true ((header_title (GTK_WIDGET (dialog)) != NULL) == (i != 2));
        if (g_str_equal (data, "add-printer")) {
            select_printer (dialog);
            assert_fits (GTK_WIDGET (dialog), width, height);
            gtk_stack_set_visible_child_name (GTK_STACK (gtk_widget_get_template_child (
                                                  GTK_WIDGET (dialog), PP_TYPE_NEW_PRINTER_DIALOG, "dialog_stack")),
                                              "authentication-page");
            spin (250);
            assert_fits (GTK_WIDGET (dialog), width, height);
        } else if (g_str_equal (data, "mouse")) {
            GtkWidget *stack = find (GTK_WIDGET (dialog), ADW_TYPE_VIEW_STACK, NULL);
            GtkAdjustment *scroll;

            adw_view_stack_set_visible_child (ADW_VIEW_STACK (stack), gtk_widget_get_last_child (stack));
            spin (300);
            assert_fits (GTK_WIDGET (dialog), width, height);
            /* there is something to scroll, and it starts at the top */
            scroll = gtk_scrolled_window_get_vadjustment (
                GTK_SCROLLED_WINDOW (find (stack, GTK_TYPE_SCROLLED_WINDOW, NULL)));
            g_assert_cmpfloat (gtk_adjustment_get_upper (scroll), >, gtk_adjustment_get_page_size (scroll) + 50);
            g_assert_cmpfloat (gtk_adjustment_get_value (scroll), ==, 0);
        }

        if (g_str_equal (data, "options")) {
            GtkWidget *notebook = find (GTK_WIDGET (dialog), GTK_TYPE_NOTEBOOK, NULL);
            GtkWidget *groups = find (GTK_WIDGET (dialog), GTK_TYPE_DROP_DOWN, NULL);
            GtkWidget *list = find (GTK_WIDGET (dialog), GTK_TYPE_TREE_VIEW, NULL);

            g_assert_cmpint (gtk_notebook_get_n_pages (GTK_NOTEBOOK (notebook)), ==, 2);
            g_assert_cmpint (gtk_notebook_get_current_page (GTK_NOTEBOOK (notebook)), ==, 0);
            if (i == 1) {
                /* the list of the groups is beside them */
                g_assert_nonnull (list);
                g_assert_false (gtk_widget_is_ancestor (groups, gtk_widget_get_parent (notebook))
                                && !gtk_widget_is_ancestor (groups, notebook));
            } else {
                g_assert_null (list);
                g_assert_true (gtk_widget_get_parent (groups) == gtk_widget_get_parent (notebook));
                gtk_drop_down_set_selected (GTK_DROP_DOWN (groups), 1);
                spin (100);
                g_assert_cmpint (gtk_notebook_get_current_page (GTK_NOTEBOOK (notebook)), ==, 1);
                assert_fits (GTK_WIDGET (dialog), width, height);
            }
        }

        gtk_window_destroy (GTK_WINDOW (window));
        spin (50);
    }
    set_large_text (FALSE);
}

static void
test_buttons (gconstpointer data)
{
#ifdef HAVE_PRIEL
    GtkWidget *window = new_window (SHORT, LONG);
    AdwDialog *dialog = new_dialog (data);
    GtkWidget *button;

    adw_dialog_present (dialog, window);
    spin (300);
    /* the mouse test has two pages to choose from in the middle of the bar, which Priel leaves as they are */
    button = find_header_button (find (GTK_WIDGET (dialog), ADW_TYPE_HEADER_BAR, NULL));
    g_assert_nonnull (button);
    g_assert_cmpint (reach (window, button), >=, 21);
    gtk_window_destroy (GTK_WINDOW (window));
    spin (50);
#else
    g_test_skip ("built without Priel");
#endif
}

static GtkTreeView *
driver_list (AdwDialog *dialog, const char *name)
{
    return GTK_TREE_VIEW (gtk_widget_get_template_child (GTK_WIDGET (dialog), PP_TYPE_PPD_SELECTION_DIALOG, name));
}

/* The height from one row to the next */
static int
row_height (GtkTreeView *tree)
{
    GtkTreePath *path = gtk_tree_path_new_first ();
    GdkRectangle area;

    gtk_tree_view_get_background_area (tree, path, NULL, &area);
    gtk_tree_path_free (path);

    return area.height;
}

/* The rows of both lists take a finger while the dialog has the class for it, also when it comes and goes */
static void
test_driver_rows (void)
{
    static const char *const lists[] = { "ppd_selection_manufacturers_treeview", "ppd_selection_models_treeview" };
    GtkWidget *window = new_window (SHORT, LONG);
    GtkWidget *content = adw_window_get_content (ADW_WINDOW (window));
    AdwDialog *dialog = new_driver_dialog ();
    GtkTreePath *path = gtk_tree_path_new_first ();

    adw_dialog_present (dialog, window);
    /* the drivers of the only manufacturer */
    gtk_tree_selection_select_path (gtk_tree_view_get_selection (driver_list (dialog, lists[0])), path);
    gtk_tree_path_free (path);
    for (int i = 0; i < 4; i++) {
        gboolean touch = i % 2 == 0;

        set_large_text (i >= 2);
        if (touch)
            gtk_widget_add_css_class (content, "priel-touch");
        else
            gtk_widget_remove_css_class (content, "priel-touch");
        cc_util_update_touch_dialogs (content, g_object_get_data (G_OBJECT (window), "dialogs"));
        spin (300);
        for (guint j = 0; j < G_N_ELEMENTS (lists); j++) {
            int height = row_height (driver_list (dialog, lists[j]));

            g_test_message ("a row of %s is %d high", lists[j], height);
            if (touch)
                g_assert_cmpint (height, >=, 44);
            else
                g_assert_cmpint (height, <, 40);
        }
    }
    set_large_text (FALSE);
    gtk_window_destroy (GTK_WINDOW (window));
    spin (50);
}

static void
activate (GtkWidget *button)
{
    g_assert_nonnull (button);
    g_signal_emit_by_name (button, "clicked");
}

/* What the dialog does itself on Escape, or what every sheet does */
static void
press_escape (GtkWidget *dialog)
{
    GtkWidget *content = adw_dialog_get_child (ADW_DIALOG (dialog));
    g_autoptr(GListModel) controllers = gtk_widget_observe_controllers (content);

    for (guint i = 0; i < g_list_model_get_n_items (controllers); i++) {
        g_autoptr(GListModel) shortcuts = g_list_model_get_item (controllers, i);

        for (guint j = 0; GTK_IS_SHORTCUT_CONTROLLER (shortcuts) && j < g_list_model_get_n_items (shortcuts); j++) {
            g_autoptr(GtkShortcut) shortcut = g_list_model_get_item (shortcuts, j);
            g_autofree char *trigger = gtk_shortcut_trigger_to_string (gtk_shortcut_get_trigger (shortcut));

            if (g_str_equal (trigger, "Escape")) {
                gtk_shortcut_action_activate (gtk_shortcut_get_action (shortcut), GTK_SHORTCUT_ACTION_EXCLUSIVE,
                                              content, NULL);
                return;
            }
        }
    }
    gtk_widget_activate_action (content, "sheet.close", NULL);
}

/* Cancel, Escape and the way the system goes back each answer with "cancel", and once: a sheet takes taps until it is
 * off the screen */
static void
test_cancel (gconstpointer data)
{
    /* there is only something to wait for with them */
    g_object_set (gtk_settings_get_default (), "gtk-enable-animations", TRUE, NULL);
    for (int i = 0; i < 3; i++) {
        GtkWidget *window = new_window (SHORT, LONG);
        AdwDialog *dialog = new_dialog (data);
        GtkWidget *button;

        g_object_add_weak_pointer (G_OBJECT (dialog), (gpointer *) &dialog);
        adw_dialog_present (dialog, window);
        spin (500);
        button = find (GTK_WIDGET (dialog), GTK_TYPE_BUTTON, "_Cancel");
        answers = 0;
        last_answer = 0;
        for (int again = 0; again < 2; again++) {
            if (i == 0)
                activate (button);
            else if (i == 1)
                press_escape (GTK_WIDGET (dialog));
            else
                adw_dialog_close (dialog);
        }
        g_assert_cmpint (answers, ==, 1);
        g_assert_cmpint (last_answer, ==, GTK_RESPONSE_CANCEL);
        spin (700);
        g_assert_null (adw_window_get_visible_dialog (ADW_WINDOW (window)));
        g_assert_null (dialog);
        gtk_window_destroy (GTK_WINDOW (window));
        spin (50);
    }
    g_object_set (gtk_settings_get_default (), "gtk-enable-animations", FALSE, NULL);
}

/* Options and the mouse test have nothing to answer; they only close */
static void
test_close (gconstpointer data)
{
    GtkWidget *window = new_window (SHORT, LONG);
    AdwDialog *dialog = new_dialog (data);

    g_object_add_weak_pointer (G_OBJECT (dialog), (gpointer *) &dialog);
    adw_dialog_present (dialog, window);
    spin (300);
    g_assert_true (adw_dialog_close (dialog));
    spin (300);
    g_assert_null (adw_window_get_visible_dialog (ADW_WINDOW (window)));
    g_assert_null (dialog);
    gtk_window_destroy (GTK_WINDOW (window));
}

/* A printer that needs no driver is added at once, and once */
static void
test_add (void)
{
    GtkWidget *window = new_window (SHORT, LONG);
    AdwDialog *dialog = new_printer_dialog (FALSE);
    GtkWidget *button;

    g_object_set (gtk_settings_get_default (), "gtk-enable-animations", TRUE, NULL);
    adw_dialog_present (dialog, window);
    spin (500);
    select_printer (dialog);
    button = find (GTK_WIDGET (dialog), GTK_TYPE_BUTTON, "_Add");
    answers = 0;
    activate (button);
    activate (button);
    g_assert_cmpint (answers, ==, 1);
    g_assert_cmpint (last_answer, ==, GTK_RESPONSE_OK);
    spin (700);
    gtk_window_destroy (GTK_WINDOW (window));
    g_object_set (gtk_settings_get_default (), "gtk-enable-animations", FALSE, NULL);
}

/* The question for the driver is above the dialog; its answer ends both */
static void
test_add_with_driver (void)
{
    for (int i = 0; i < 2; i++) {
        GtkWidget *window = new_window (SHORT, LONG);
        AdwDialog *dialog = new_printer_dialog (TRUE), *driver;

        adw_dialog_present (dialog, window);
        spin (300);
        select_printer (dialog);
        answers = 0;
        activate (find (GTK_WIDGET (dialog), GTK_TYPE_BUTTON, "_Add"));
        spin (300);
        g_assert_cmpint (answers, ==, 0);
        driver = adw_window_get_visible_dialog (ADW_WINDOW (window));
        g_assert_true (PP_IS_PPD_SELECTION_DIALOG (driver));

        if (i == 0) {
            activate (find (GTK_WIDGET (driver), GTK_TYPE_BUTTON, "_Cancel"));
            g_assert_cmpint (last_answer, ==, GTK_RESPONSE_CANCEL);
        } else {
            GtkWidget *select = GTK_WIDGET (gtk_widget_get_template_child (
                GTK_WIDGET (driver), PP_TYPE_PPD_SELECTION_DIALOG, "ppd_selection_select_button"));

            gtk_widget_set_sensitive (select, TRUE);
            activate (select);
            g_assert_cmpint (last_answer, ==, GTK_RESPONSE_OK);
        }
        g_assert_cmpint (answers, ==, 1);
        spin (300);
        g_assert_null (adw_window_get_visible_dialog (ADW_WINDOW (window)));
        gtk_window_destroy (GTK_WINDOW (window));
        spin (50);
    }
}

static void
done_cb (GtkWidget *window, GVariant *response, gpointer user_data)
{
    answers++;
    g_assert_null (response);
}

/* The window for global shortcuts belongs to the window of an app, in another process: it stays one */
static void
test_global_shortcuts (void)
{
    GtkWidget *window = GTK_WIDGET (cc_global_shortcut_dialog_new ("org.example.Harbour", "", NULL));
    GtkWidget *button;
    int minimum;

    g_signal_connect (window, "done", G_CALLBACK (done_cb), NULL);
    use_long_labels (window);
    gtk_window_set_default_size (GTK_WINDOW (window), SHORT, LONG);
    gtk_window_present (GTK_WINDOW (window));
    spin (300);
    button = find (window, GTK_TYPE_BUTTON, "_Abbrechen");
#ifdef HAVE_PRIEL
    g_assert_cmpint (reach (window, button), >=, 21);
#endif
    g_assert_nonnull (header_title (window));
    set_large_text (TRUE);
    spin (200);
    g_assert_null (header_title (window));
    gtk_widget_measure (window, GTK_ORIENTATION_HORIZONTAL, -1, &minimum, NULL, NULL, NULL);
    g_assert_cmpint (minimum, <=, SHORT);
    gtk_widget_measure (adw_window_get_content (ADW_WINDOW (window)), GTK_ORIENTATION_HORIZONTAL, -1, &minimum, NULL,
                        NULL, NULL);
    g_assert_cmpint (minimum, <=, SHORT);
    set_large_text (FALSE);

    /* as wide as on a desktop, and back */
    gtk_window_set_default_size (GTK_WINDOW (window), 520, LONG);
    spin (300);
    g_assert_cmpint (reach (window, button), <, 21);
#ifdef HAVE_PRIEL
    gtk_window_set_default_size (GTK_WINDOW (window), SHORT, LONG);
    spin (300);
    g_assert_cmpint (reach (window, button), >=, 21);

    /* also in what opens from it */
    {
        AdwDialog *dialog = adw_dialog_new ();

        adw_dialog_present (dialog, window);
        g_assert_true (gtk_widget_has_css_class (GTK_WIDGET (dialog), "priel-touch"));
        adw_dialog_force_close (dialog);
        spin (200);
    }
#endif

    answers = 0;
    gtk_widget_activate_action (button, "window.close", NULL);
    g_assert_cmpint (answers, ==, 1);
    gtk_window_destroy (GTK_WINDOW (window));
}

int
main (int argc, char **argv)
{
    static const char *const names[] = { "add-printer", "driver", "options", "mouse" };
    g_autoptr(GtkCssProvider) style = NULL;

    gtk_test_init (&argc, &argv, NULL);
    /* they warn that the services they ask are not here */
    g_log_set_always_fatal (G_LOG_FATAL_MASK | G_LOG_LEVEL_CRITICAL);
    adw_init ();
#ifdef HAVE_PRIEL
    priel_init ();
#endif
    g_resources_register (cc_common_get_resource ());
    g_resources_register (cc_mouse_get_resource ());
    g_resources_register (cc_printers_get_resource ());
    style = gtk_css_provider_new ();
    gtk_css_provider_load_from_path (style, TEST_TOPSRCDIR "/shell/style.css");
    gtk_style_context_add_provider_for_display (gdk_display_get_default (), GTK_STYLE_PROVIDER (style),
                                                GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_set (gtk_settings_get_default (), "gtk-font-name", "Sans 11", "gtk-enable-animations", FALSE, NULL);

    for (guint i = 0; i < G_N_ELEMENTS (names); i++) {
        g_autofree char *fits = g_strconcat ("/dialogs-narrow/fits/", names[i], NULL);
        g_autofree char *buttons = g_strconcat ("/dialogs-narrow/buttons/", names[i], NULL);
        g_autofree char *closes = g_strconcat ("/dialogs-narrow/closes/", names[i], NULL);

        g_test_add_data_func (fits, names[i], test_fits);
        g_test_add_data_func (buttons, names[i], test_buttons);
        g_test_add_data_func (closes, names[i], i < 2 ? test_cancel : test_close);
    }
    g_test_add_func ("/dialogs-narrow/driver-rows", test_driver_rows);
    g_test_add_func ("/dialogs-narrow/add", test_add);
    g_test_add_func ("/dialogs-narrow/add-with-driver", test_add_with_driver);
    g_test_add_func ("/dialogs-narrow/global-shortcuts", test_global_shortcuts);

    return g_test_run ();
}
