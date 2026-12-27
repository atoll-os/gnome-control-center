/*
 * Copyright (C) 2026 The Atoll authors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "config.h"

#include "cc-alerts-page.h"

/* The settings of cellbroadcastd, which not every system has. It shows an
 * alert when "send-notifications" is on and "send-notifications-filter" is
 * empty or has the alert's level. Its key "levels" has no effect: nothing
 * reads it, as of cellbroadcastd 0.0.3. */
#define CBD_SCHEMA "org.freedesktop.cbd"
#define SHOW_KEY "send-notifications"
#define FILTER_KEY "send-notifications-filter"

/* The level that is on whenever alerts are: it has no switch */
#define HIGHEST_LEVEL "presidential"

#define N_LEVELS 5

struct _CcAlertsPage {
    AdwNavigationPage parent_instance;

    GSettings *settings;

    AdwSwitchRow *show_row;
    AdwSwitchRow *extreme_row;
    AdwSwitchRow *severe_row;
    AdwSwitchRow *public_safety_row;
    AdwSwitchRow *amber_row;
    AdwSwitchRow *test_row;

    struct {
        const char *nick;
        AdwSwitchRow *row;
    } levels[N_LEVELS];

    /* The rows follow the settings: not to be written back */
    gboolean updating;
};

G_DEFINE_FINAL_TYPE (CcAlertsPage, cc_alerts_page, ADW_TYPE_NAVIGATION_PAGE)

static void
filter_changed_cb (CcAlertsPage *self)
{
    g_auto (GStrv) filter = g_settings_get_strv (self->settings, FILTER_KEY);

    self->updating = TRUE;
    for (guint i = 0; i < N_LEVELS; i++)
        adw_switch_row_set_active (self->levels[i].row, filter[0] == NULL
                                                            || g_strv_contains ((const char *const *) filter,
                                                                                self->levels[i].nick));
    self->updating = FALSE;
}

/* An empty filter lets everything through, so the highest level is always written */
static void
level_changed_cb (CcAlertsPage *self)
{
    const char *filter[N_LEVELS + 2] = { HIGHEST_LEVEL, NULL };
    guint n = 1;

    if (self->updating)
        return;

    for (guint i = 0; i < N_LEVELS; i++) {
        if (adw_switch_row_get_active (self->levels[i].row))
            filter[n++] = self->levels[i].nick;
    }
    g_settings_set_strv (self->settings, FILTER_KEY, filter);
}

static void
cc_alerts_page_dispose (GObject *object)
{
    CcAlertsPage *self = CC_ALERTS_PAGE (object);

    g_clear_object (&self->settings);

    G_OBJECT_CLASS (cc_alerts_page_parent_class)->dispose (object);
}

static void
cc_alerts_page_class_init (CcAlertsPageClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS (klass);
    GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

    object_class->dispose = cc_alerts_page_dispose;

    gtk_widget_class_set_template_from_resource (widget_class,
                                                 "/org/gnome/control-center/notifications/cc-alerts-page.ui");

    gtk_widget_class_bind_template_child (widget_class, CcAlertsPage, show_row);
    gtk_widget_class_bind_template_child (widget_class, CcAlertsPage, extreme_row);
    gtk_widget_class_bind_template_child (widget_class, CcAlertsPage, severe_row);
    gtk_widget_class_bind_template_child (widget_class, CcAlertsPage, public_safety_row);
    gtk_widget_class_bind_template_child (widget_class, CcAlertsPage, amber_row);
    gtk_widget_class_bind_template_child (widget_class, CcAlertsPage, test_row);
}

static void
cc_alerts_page_init (CcAlertsPage *self)
{
    static const char *const nicks[N_LEVELS] = { "extreme", "severe", "public-safety", "amber", "test" };

    gtk_widget_init_template (GTK_WIDGET (self));

    AdwSwitchRow *rows[N_LEVELS] = { self->extreme_row, self->severe_row, self->public_safety_row, self->amber_row,
                                     self->test_row };

    self->settings = g_settings_new (CBD_SCHEMA);
    g_settings_bind (self->settings, SHOW_KEY, self->show_row, "active", G_SETTINGS_BIND_DEFAULT);

    for (guint i = 0; i < N_LEVELS; i++) {
        self->levels[i].nick = nicks[i];
        self->levels[i].row = rows[i];
        g_signal_connect_object (rows[i], "notify::active", G_CALLBACK (level_changed_cb), self, G_CONNECT_SWAPPED);
    }
    g_signal_connect_object (self->settings, "changed::" FILTER_KEY, G_CALLBACK (filter_changed_cb), self,
                             G_CONNECT_SWAPPED);
    filter_changed_cb (self);
}

/* Whether there is a cellbroadcastd whose settings the page can change */
gboolean
cc_alerts_page_is_supported (void)
{
    g_autoptr (GSettingsSchema) schema =
        g_settings_schema_source_lookup (g_settings_schema_source_get_default (), CBD_SCHEMA, TRUE);

    return schema != NULL && g_settings_schema_has_key (schema, SHOW_KEY)
           && g_settings_schema_has_key (schema, FILTER_KEY);
}

CcAlertsPage *
cc_alerts_page_new (void)
{
    return g_object_new (CC_TYPE_ALERTS_PAGE, NULL);
}
