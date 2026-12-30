/*
 * The window as narrow as a phone's and as wide as a desktop's: how large the buttons in its header bars and in those
 * of its dialogs are for a finger, where the search entry is, what the main menu is, and which page of a panel is shown.
 *
 * Copyright The Atoll authors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "config.h"

#include <adwaita.h>
#include <glib/gstdio.h>
#ifdef HAVE_PRIEL
#include <priel.h>
#endif

#include "shell/cc-panel-loader.h"
#include "shell/cc-panel.h"
#include "shell/cc-shell-model.h"
#include "shell/cc-window.h"
#include "shell/resources.h"

#define NARROW 360
#define WIDE 900

/* A panel with nothing but a button */
#define TEST_TYPE_PANEL (test_panel_get_type ())
G_DECLARE_FINAL_TYPE (TestPanel, test_panel, TEST, PANEL, CcPanel)

struct _TestPanel {
    CcPanel parent_instance;
};

G_DEFINE_FINAL_TYPE (TestPanel, test_panel, CC_TYPE_PANEL)

static void
test_panel_class_init (TestPanelClass *klass)
{
}

static void
test_panel_init (TestPanel *self)
{
    GtkWidget *view = adw_toolbar_view_new ();

    adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (view), adw_header_bar_new ());
    adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (view), gtk_button_new_with_label ("Content"));
    adw_navigation_page_set_child (ADW_NAVIGATION_PAGE (self), view);
}

/* A panel with pages behind it: two that are there from the start and one that is made when it is asked for */
#define LAGOON_TYPE_PANEL (lagoon_panel_get_type ())
G_DECLARE_FINAL_TYPE (LagoonPanel, lagoon_panel, LAGOON, PANEL, CcPanel)

struct _LagoonPanel {
    CcPanel parent_instance;
};

G_DEFINE_FINAL_TYPE (LagoonPanel, lagoon_panel, CC_TYPE_PANEL)

#define REEF_TYPE_PAGE (reef_page_get_type ())
G_DECLARE_FINAL_TYPE (ReefPage, reef_page, REEF, PAGE, AdwNavigationPage)

struct _ReefPage {
    AdwNavigationPage parent_instance;
};

G_DEFINE_FINAL_TYPE (ReefPage, reef_page, ADW_TYPE_NAVIGATION_PAGE)

static void
reef_page_class_init (ReefPageClass *klass)
{
}

static void
reef_page_init (ReefPage *self)
{
    adw_navigation_page_set_tag (ADW_NAVIGATION_PAGE (self), "reef");
    adw_navigation_page_set_child (ADW_NAVIGATION_PAGE (self), gtk_button_new_with_label ("reef"));
}

static void
lagoon_panel_class_init (LagoonPanelClass *klass)
{
}

static void
lagoon_panel_init (LagoonPanel *self)
{
    const char *tags[] = { "bay", "cove" };

    adw_navigation_page_set_child (ADW_NAVIGATION_PAGE (self), gtk_button_new_with_label ("Content"));
    for (guint i = 0; i < G_N_ELEMENTS (tags); i++) {
        GtkWidget *child = gtk_button_new_with_label (tags[i]);

        cc_panel_add_subpage (CC_PANEL (self), tags[i], adw_navigation_page_new_with_tag (child, tags[i], tags[i]));
    }
    cc_panel_add_static_subpage (CC_PANEL (self), "reef", REEF_TYPE_PAGE);
}

static CcPanelLoaderVtable panels[] = {
    { "harbour", test_panel_get_type, NULL },
    { "island", test_panel_get_type, NULL },
    { "lagoon", lagoon_panel_get_type, NULL },
};

static void
spin (guint ms)
{
    gint64 end = g_get_monotonic_time () + ms * 1000;

    while (g_get_monotonic_time () < end) {
        if (!g_main_context_iteration (NULL, FALSE))
            g_usleep (2000);
    }
}

static GtkWidget *
find (GtkWidget *widget, GType type, const char *tooltip)
{
    if (G_TYPE_CHECK_INSTANCE_TYPE (widget, type) && gtk_widget_get_mapped (widget)
        && (tooltip == NULL || g_strcmp0 (gtk_widget_get_tooltip_text (widget), tooltip) == 0))
        return widget;
    for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
        GtkWidget *found = find (child, type, tooltip);

        if (found != NULL)
            return found;
    }

    return NULL;
}

static GtkWidget *
new_window (int width)
{
    g_autoptr(CcShellModel) model = cc_shell_model_new ();
    GtkWidget *window = g_object_new (CC_TYPE_WINDOW, "model", model, NULL);
    GtkWidget *split_view;

    gtk_window_set_default_size (GTK_WINDOW (window), width, 780);
    gtk_window_present (GTK_WINDOW (window));
    spin (300);
    /* the frame takes a few pixels where nothing composites */
    g_assert_cmpint (ABS (gtk_widget_get_width (window) - width), <=, 20);

    /* it opens with the last panel; the list is behind it */
    split_view = find (window, ADW_TYPE_NAVIGATION_SPLIT_VIEW, NULL);
    adw_navigation_split_view_set_show_content (ADW_NAVIGATION_SPLIT_VIEW (split_view), FALSE);
    spin (200);

    return window;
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

static GtkWidget *
search_entry (GtkWidget *window)
{
    return find (window, GTK_TYPE_SEARCH_ENTRY, NULL);
}

static gboolean
has_focus (GtkWidget *window, GtkWidget *widget)
{
    GtkWidget *focus = gtk_window_get_focus (GTK_WINDOW (window));

    return focus != NULL && (focus == widget || gtk_widget_is_ancestor (focus, widget));
}

static void
test_header_buttons (void)
{
#ifdef HAVE_PRIEL
    GtkWidget *window = new_window (NARROW);
    GtkWidget *split_view = find (window, ADW_TYPE_NAVIGATION_SPLIT_VIEW, NULL);
    GtkWidget *menu = find (window, GTK_TYPE_MENU_BUTTON, NULL);
    GtkWidget *header = find (window, ADW_TYPE_HEADER_BAR, NULL);
    int height = gtk_widget_get_height (header);

    g_assert_nonnull (menu);
    g_assert_cmpint (reach (window, menu), >=, 21);

    /* the bar is as high as without it */
    gtk_widget_remove_css_class (split_view, "priel-touch");
    spin (100);
    g_assert_cmpint (reach (window, menu), <, 21);
    g_assert_cmpint (gtk_widget_get_height (header), ==, height);
    gtk_window_destroy (GTK_WINDOW (window));

    /* a wide window is for a mouse */
    window = new_window (WIDE);
    split_view = find (window, ADW_TYPE_NAVIGATION_SPLIT_VIEW, NULL);
    g_assert_false (gtk_widget_has_css_class (split_view, "priel-touch"));
    gtk_window_destroy (GTK_WINDOW (window));
#else
    g_test_skip ("built without Priel");
#endif
}

static void
test_search_narrow (void)
{
    GtkWidget *window = new_window (NARROW);
    GtkWidget *entry = search_entry (window);
    AdwNavigationSplitView *split_view = ADW_NAVIGATION_SPLIT_VIEW (find (window, ADW_TYPE_NAVIGATION_SPLIT_VIEW, NULL));
    graphene_rect_t bounds;

    /* there without a button, below the list, and without the focus, which would open the keyboard */
    g_assert_nonnull (entry);
    g_assert_null (gtk_widget_get_ancestor (entry, GTK_TYPE_SEARCH_BAR));
    g_assert_cmpint (gtk_widget_get_height (entry), >=, 44);
    g_assert_true (gtk_widget_compute_bounds (entry, window, &bounds));
    g_assert_cmpfloat (bounds.origin.y, >, 700);
    g_assert_false (has_focus (window, entry));
    g_assert_null (find (window, GTK_TYPE_TOGGLE_BUTTON, "Search"));

    /* a result opens its panel, and the way back leads to the whole list */
    gtk_widget_grab_focus (entry);
    gtk_editable_set_text (GTK_EDITABLE (entry), "island");
    spin (300);
    g_signal_emit_by_name (entry, "activate");
    spin (300);
    g_assert_true (adw_navigation_split_view_get_show_content (split_view));
    g_assert_cmpstr (gtk_editable_get_text (GTK_EDITABLE (entry)), ==, "");
    g_assert_false (has_focus (window, entry));
    adw_navigation_split_view_set_show_content (split_view, FALSE);
    spin (300);
    g_assert_false (has_focus (window, entry));

    /* Escape */
    gtk_widget_grab_focus (entry);
    gtk_editable_set_text (GTK_EDITABLE (entry), "island");
    g_signal_emit_by_name (entry, "stop-search");
    spin (100);
    g_assert_cmpstr (gtk_editable_get_text (GTK_EDITABLE (entry)), ==, "");
    g_assert_false (has_focus (window, entry));

    gtk_window_destroy (GTK_WINDOW (window));
}

static void
test_search_wide (void)
{
    GtkWidget *window = new_window (WIDE);
    GtkWidget *button = find (window, GTK_TYPE_TOGGLE_BUTTON, "Search");
    GtkWidget *entry;

    /* as upstream: a button opens the search bar */
    g_assert_nonnull (button);
    g_assert_false (gtk_toggle_button_get_active (GTK_TOGGLE_BUTTON (button)));
    gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (button), TRUE);
    spin (400);
    entry = search_entry (window);
    g_assert_nonnull (entry);
    g_assert_nonnull (gtk_widget_get_ancestor (entry, GTK_TYPE_SEARCH_BAR));
    g_assert_cmpint (gtk_widget_get_height (entry), <, 44);

    /* the search goes on when the window gets narrow, and wide again */
    gtk_editable_set_text (GTK_EDITABLE (entry), "isl");
    gtk_window_set_default_size (GTK_WINDOW (window), NARROW, 780);
    spin (400);
    g_assert_cmpint (gtk_widget_get_width (window), <=, NARROW);
    g_assert_true (search_entry (window) == entry);
    g_assert_null (gtk_widget_get_ancestor (entry, GTK_TYPE_SEARCH_BAR));
    g_assert_cmpstr (gtk_editable_get_text (GTK_EDITABLE (entry)), ==, "isl");
    gtk_window_set_default_size (GTK_WINDOW (window), WIDE, 780);
    spin (400);
    g_assert_true (search_entry (window) == entry);
    g_assert_nonnull (gtk_widget_get_ancestor (entry, GTK_TYPE_SEARCH_BAR));
    g_assert_cmpstr (gtk_editable_get_text (GTK_EDITABLE (entry)), ==, "isl");

    gtk_window_destroy (GTK_WINDOW (window));
}

static AdwDialog *
visible_dialog (GtkWidget *window)
{
    return adw_application_window_get_visible_dialog (ADW_APPLICATION_WINDOW (window));
}

static void
test_dialogs (void)
{
#ifdef HAVE_PRIEL
    GtkWidget *window = new_window (NARROW);

    /* the second one is opened in the wide window */
    for (int i = 0; i < 2; i++) {
        AdwDialog *dialog = adw_dialog_new ();
        GtkWidget *view = adw_toolbar_view_new ();
        GtkWidget *header = adw_header_bar_new ();
        GtkWidget *button = gtk_button_new_from_icon_name ("list-add-symbolic");

        adw_header_bar_pack_start (ADW_HEADER_BAR (header), button);
        adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (view), header);
        adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (view), gtk_label_new ("Content"));
        adw_dialog_set_child (dialog, view);
        adw_dialog_set_content_height (dialog, 400);
        adw_dialog_present (dialog, window);
        spin (300);
        if (i == 0)
            g_assert_cmpint (reach (window, button), >=, 21);
        else
            g_assert_cmpint (reach (window, button), <, 21);

        /* an open dialog follows the window */
        gtk_window_set_default_size (GTK_WINDOW (window), i == 0 ? WIDE : NARROW, 780);
        spin (400);
        if (i == 0)
            g_assert_cmpint (reach (window, button), <, 21);
        else
            g_assert_cmpint (reach (window, button), >=, 21);

        if (i == 0) {
            adw_dialog_force_close (dialog);
            spin (100);
        }
    }

    /* with a dialog open */
    gtk_window_destroy (GTK_WINDOW (window));
    spin (100);
#else
    g_test_skip ("built without Priel");
#endif
}

/* Another panel closes a dialog and the one it opened */
static void
test_dialogs_closed (void)
{
    GtkWidget *window = new_window (NARROW);
    g_autoptr(GListModel) dialogs = adw_application_window_get_dialogs (ADW_APPLICATION_WINDOW (window));

    /* the last panel may be any of them */
    g_assert_true (cc_window_set_active_panel_from_id (CC_WINDOW (window), "harbour", NULL, NULL));
    spin (200);

    for (int i = 0; i < 2; i++) {
        AdwDialog *dialog = adw_dialog_new ();

        adw_dialog_set_child (dialog, gtk_label_new ("Content"));
        /* some of them ask first */
        adw_dialog_set_can_close (dialog, FALSE);
        adw_dialog_present (dialog, window);
        spin (200);
    }
    g_assert_cmpint (g_list_model_get_n_items (dialogs), ==, 2);

    g_assert_true (cc_window_set_active_panel_from_id (CC_WINDOW (window), "island", NULL, NULL));
    spin (300);
    g_assert_cmpint (g_list_model_get_n_items (dialogs), ==, 0);
    gtk_window_destroy (GTK_WINDOW (window));
}

/* As from another app, or from the shell; without a page when it is NULL */
static void
launch (GtkWidget *window, const char *panel, const char *page)
{
    g_autoptr(GVariant) parameters = NULL;

    if (page != NULL)
        parameters = g_variant_ref_sink (g_variant_new_parsed ("[<%s>]", page));
    g_assert_true (cc_window_set_active_panel_from_id (CC_WINDOW (window), panel, parameters, NULL));
    spin (100);
}

/* The pages from the panel's own to the one that is shown */
static void
assert_pages (GtkWidget *window, const char *expected)
{
    AdwNavigationView *view = cc_window_get_navigation_view (CC_WINDOW (window));
    g_autoptr(GListModel) stack = adw_navigation_view_get_navigation_stack (view);
    g_autoptr(GString) pages = g_string_new (NULL);

    for (guint i = 0; i < g_list_model_get_n_items (stack); i++) {
        g_autoptr(AdwNavigationPage) page = g_list_model_get_item (stack, i);
        const char *tag = adw_navigation_page_get_tag (page);

        g_string_append_printf (pages, "%s ", CC_IS_PANEL (page) ? "panel" : tag ? tag : "?");
    }
    g_assert_cmpstr (pages->str, ==, expected);
}

static gboolean
is_own_page (GtkWidget *window, AdwNavigationPage *page)
{
    g_autoptr(CcPanel) panel = cc_window_get_active_panel (CC_WINDOW (window));
    g_autoptr(GList) pages = cc_panel_get_subpages (panel);

    return g_list_find (pages, page) != NULL;
}

/* The pages that a panel is asked for, mostly while it is open already */
static void
test_subpages (void)
{
    GtkWidget *window = new_window (NARROW);
    AdwNavigationView *view = cc_window_get_navigation_view (CC_WINDOW (window));
    g_autoptr(GListModel) dialogs = adw_application_window_get_dialogs (ADW_APPLICATION_WINDOW (window));
    AdwNavigationSplitView *split_view = ADW_NAVIGATION_SPLIT_VIEW (find (window, ADW_TYPE_NAVIGATION_SPLIT_VIEW, NULL));
    AdwNavigationPage *page;
    AdwDialog *dialog;

    /* from another panel, as upstream */
    launch (window, "harbour", NULL);
    launch (window, "lagoon", "bay");
    assert_pages (window, "panel bay ");
    launch (window, "harbour", NULL);
    launch (window, "lagoon", NULL);
    assert_pages (window, "panel ");

    /* its own page, not the one of the panel that was there before */
    launch (window, "harbour", NULL);
    launch (window, "lagoon", "cove");
    assert_pages (window, "panel cove ");
    g_assert_true (is_own_page (window, adw_navigation_view_get_visible_page (view)));
    launch (window, "harbour", NULL);
    launch (window, "lagoon", NULL);

    /* from its first page, also when the list is in front of it */
    launch (window, "lagoon", "bay");
    assert_pages (window, "panel bay ");
    g_assert_true (adw_navigation_view_pop (view));
    adw_navigation_split_view_set_show_content (split_view, FALSE);
    launch (window, "lagoon", "bay");
    assert_pages (window, "panel bay ");
    g_assert_true (adw_navigation_split_view_get_show_content (split_view));

    /* from another page, and to one that is new; the way back leads to the panel */
    launch (window, "lagoon", "cove");
    assert_pages (window, "panel cove ");
    launch (window, "lagoon", "reef");
    assert_pages (window, "panel reef ");

    /* the page that is shown stays as it is, with its dialog */
    page = adw_navigation_view_get_visible_page (view);
    dialog = adw_dialog_new ();
    adw_dialog_set_child (dialog, gtk_label_new ("Content"));
    adw_dialog_present (dialog, window);
    spin (100);
    launch (window, "lagoon", "reef");
    assert_pages (window, "panel reef ");
    g_assert_true (adw_navigation_view_get_visible_page (view) == page);
    g_assert_cmpint (g_list_model_get_n_items (dialogs), ==, 1);

    /* one that does not exist changes nothing */
    launch (window, "lagoon", "desert");
    assert_pages (window, "panel reef ");
    g_assert_cmpint (g_list_model_get_n_items (dialogs), ==, 1);

    /* a dialog does not hide the new page */
    launch (window, "lagoon", "bay");
    assert_pages (window, "panel bay ");
    g_assert_cmpint (g_list_model_get_n_items (dialogs), ==, 0);

    /* without a page it is the panel's own, and once more */
    launch (window, "lagoon", NULL);
    assert_pages (window, "panel ");
    launch (window, "lagoon", NULL);
    assert_pages (window, "panel ");

    gtk_window_destroy (GTK_WINDOW (window));
}

/* A panel that opens its page itself, as Apps does, may do so while the page is open */
static void
test_push_again (void)
{
    GtkWidget *window = new_window (NARROW);
    AdwNavigationView *view = cc_window_get_navigation_view (CC_WINDOW (window));
    g_autoptr(CcPanel) panel = NULL;

    launch (window, "harbour", NULL);
    launch (window, "lagoon", "bay");
    panel = cc_window_get_active_panel (CC_WINDOW (window));
    cc_panel_push_subpage (panel, adw_navigation_view_find_page (view, "cove"));
    assert_pages (window, "panel bay cove ");
    cc_panel_push_subpage (panel, adw_navigation_view_find_page (view, "cove"));
    assert_pages (window, "panel bay cove ");
    cc_panel_push_subpage (panel, adw_navigation_view_find_page (view, "bay"));
    assert_pages (window, "panel bay ");

    gtk_window_destroy (GTK_WINDOW (window));
}

/* The actions of the menu, in their order */
static void
add_actions (GMenuModel *model, GString *actions)
{
    for (int i = 0; i < g_menu_model_get_n_items (model); i++) {
        g_autoptr(GMenuModel) section = g_menu_model_get_item_link (model, i, G_MENU_LINK_SECTION);
        g_autofree char *action = NULL;

        if (section != NULL)
            add_actions (section, actions);
        else if (g_menu_model_get_item_attribute (model, i, G_MENU_ATTRIBUTE_ACTION, "s", &action))
            g_string_append_printf (actions, "%s ", action);
    }
}

static void
test_menu_narrow (void)
{
#ifdef HAVE_PRIEL
    GtkWidget *window = new_window (NARROW);
    GtkWidget *button = find (window, GTK_TYPE_MENU_BUTTON, NULL);

    gtk_test_accessible_assert_property (button, GTK_ACCESSIBLE_PROPERTY_LABEL, "Main Menu");

    /* it opens a second time, too */
    for (int i = 0; i < 2; i++) {
        g_autoptr(GString) actions = g_string_new (NULL);
        AdwDialog *sheet;

        gtk_menu_button_popup (GTK_MENU_BUTTON (button));
        spin (300);
        sheet = visible_dialog (window);
        g_assert_true (PRIEL_IS_MENU_SHEET (sheet));
        g_assert_cmpstr (adw_dialog_get_title (sheet), ==, "Main Menu");
        add_actions (priel_menu_sheet_get_menu_model (PRIEL_MENU_SHEET (sheet)), actions);
        g_assert_cmpstr (actions->str, ==, "app.help app.about ");
        g_assert_true (gtk_menu_button_get_active (GTK_MENU_BUTTON (button)));

        if (i == 0) {
            adw_dialog_close (sheet);
            spin (300);
            g_assert_null (visible_dialog (window));
            g_assert_false (gtk_menu_button_get_active (GTK_MENU_BUTTON (button)));
        }
    }

    /* with the sheet open */
    gtk_window_destroy (GTK_WINDOW (window));
    spin (100);
#else
    g_test_skip ("built without Priel");
#endif
}

static void
test_menu_wide (void)
{
    GtkWidget *window = new_window (WIDE);
    GtkWidget *button = find (window, GTK_TYPE_MENU_BUTTON, NULL);

    /* as upstream, also after the window was narrow */
    for (int i = 0; i < 2; i++) {
        g_autoptr(GString) actions = g_string_new (NULL);

        g_assert_nonnull (gtk_menu_button_get_popover (GTK_MENU_BUTTON (button)));
        add_actions (gtk_menu_button_get_menu_model (GTK_MENU_BUTTON (button)), actions);
        g_assert_cmpstr (actions->str, ==, "app.shortcuts app.help app.about ");
        gtk_window_set_default_size (GTK_WINDOW (window), NARROW, 780);
        spin (400);
        gtk_window_set_default_size (GTK_WINDOW (window), WIDE, 780);
        spin (400);
    }
    gtk_menu_button_popup (GTK_MENU_BUTTON (button));
    spin (200);
    g_assert_null (visible_dialog (window));

    gtk_window_destroy (GTK_WINDOW (window));
}

/* what the window needs of an installed Settings: the panels' desktop files and its own settings */
static char *
install_data (void)
{
    g_autoptr(GError) error = NULL;
    g_autofree char *dir = g_dir_make_tmp ("test-window-narrow-XXXXXX", &error);
    g_autofree char *applications = g_build_filename (dir, "applications", NULL);
    const char *argv[] = { "glib-compile-schemas", "--targetdir", dir, TEST_TOPSRCDIR "/shell", NULL };
    int status;

    g_assert_no_error (error);
    g_assert_cmpint (g_mkdir (applications, 0700), ==, 0);
    for (guint i = 0; i < G_N_ELEMENTS (panels); i++) {
        g_autofree char *file = g_strdup_printf ("%s/gnome-%s-panel.desktop", applications, panels[i].name);
        g_autofree char *text = g_strdup_printf ("[Desktop Entry]\nType=Application\nName=%s\nComment=%s\n"
                                                 "Icon=emblem-system-symbolic\nExec=true\n"
                                                 "Categories=X-GNOME-DevicesSettings;\n",
                                                 panels[i].name, panels[i].name);

        g_file_set_contents (file, text, -1, &error);
        g_assert_no_error (error);
    }
    g_spawn_sync (NULL, (char **) argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL, &status, &error);
    g_assert_no_error (error);
    g_assert_cmpint (status, ==, 0);
    g_setenv ("XDG_DATA_HOME", dir, TRUE);
    g_setenv ("GSETTINGS_SCHEMA_DIR", dir, TRUE);

    return g_steal_pointer (&dir);
}

static void
remove_data (const char *dir)
{
    g_autofree char *applications = g_build_filename (dir, "applications", NULL);
    g_autofree char *schemas = g_build_filename (dir, "gschemas.compiled", NULL);

    for (guint i = 0; i < G_N_ELEMENTS (panels); i++) {
        g_autofree char *file = g_strdup_printf ("%s/gnome-%s-panel.desktop", applications, panels[i].name);

        g_unlink (file);
    }
    g_unlink (schemas);
    g_rmdir (applications);
    g_rmdir (dir);
}

int
main (int argc, char **argv)
{
    g_autofree char *dir = install_data ();
    int result;

    gtk_test_init (&argc, &argv, NULL);
    /* the subpages of System have no desktop file here, and hostnamed does not answer */
    g_log_set_always_fatal (G_LOG_FATAL_MASK | G_LOG_LEVEL_CRITICAL);
    adw_init ();
#ifdef HAVE_PRIEL
    priel_init ();
#endif
    g_resources_register (gnome_control_center_get_resource ());
    cc_panel_loader_override_vtable (panels, G_N_ELEMENTS (panels));
    g_object_set (gtk_settings_get_default (), "gtk-font-name", "Sans 11", "gtk-enable-animations", FALSE, NULL);

    g_test_add_func ("/window-narrow/header-buttons", test_header_buttons);
    g_test_add_func ("/window-narrow/search-narrow", test_search_narrow);
    g_test_add_func ("/window-narrow/search-wide", test_search_wide);
    g_test_add_func ("/window-narrow/dialogs", test_dialogs);
    g_test_add_func ("/window-narrow/dialogs-closed", test_dialogs_closed);
    g_test_add_func ("/window-narrow/subpages", test_subpages);
    g_test_add_func ("/window-narrow/push-again", test_push_again);
    g_test_add_func ("/window-narrow/menu-narrow", test_menu_narrow);
    g_test_add_func ("/window-narrow/menu-wide", test_menu_wide);

    result = g_test_run ();
    remove_data (dir);

    return result;
}
