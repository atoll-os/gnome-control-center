/* -*- mode: C; c-file-style: "gnu"; indent-tabs-mode: nil; -*- */
/*
 * Copyright (C) 2026 Pascal Garber <pascal@artandcode.studio>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "config.h"

#include <adwaita.h>
#include <glib.h>
#include <glib/gi18n-lib.h>

#include "cc-alerts-page.h"

/* The page shows the cell broadcast alert levels of the "levels" key of cellbroadcastd's
 * schema (org.freedesktop.cbd). The key holds a string array whose entries are the
 * nicks of the flags enum org.freedesktop.cbd.LcbSeverityLevel: the nicks the schema
 * knows are presidential, extreme, severe, public-safety, amber and test.
 *
 * The nicks are the bits of that enum in the order the schema lists them, so the bit of
 * a level is its place in that list. Reading the list from the schema instead of writing
 * the bits down keeps the rows right when the schema grows a level, and hides the row of
 * a level the installed schema does not have. */

#define CBD_SCHEMA "org.freedesktop.cbd"
#define CBD_LEVELS_KEY "levels"

/* the levels the page offers. "presidential" is not among them: the alerts of that
 * level are always shown and cannot be switched off. */
typedef enum {
    CBD_LEVEL_EXTREME,
    CBD_LEVEL_SEVERE,
    CBD_LEVEL_PUBLIC_SAFETY,
    CBD_LEVEL_AMBER,
    CBD_LEVEL_TEST,
    CBD_LEVEL_COUNT,
} CbdLevel;

/* the row of a level, the nick the schema knows it under and its bit */
typedef struct {
    const char *nick;
    AdwSwitchRow *row;
    guint32 bit;
} CbdLevelRow;

struct _CcAlertsPage {
    AdwNavigationPage parent_instance;

    GSettings *settings;

    /* set while the rows are moved to the key, so that the rows do not write it back */
    gboolean updating;

    AdwSwitchRow *extreme_row;
    AdwSwitchRow *severe_row;
    AdwSwitchRow *public_safety_row;
    AdwSwitchRow *amber_row;
    AdwSwitchRow *test_row;

    CbdLevelRow rows[CBD_LEVEL_COUNT];
};

G_DEFINE_FINAL_TYPE (CcAlertsPage, cc_alerts_page, ADW_TYPE_NAVIGATION_PAGE)

/* the nicks the schema's enum knows, in the order of their bits. NULL when the key is
 * not a flags key of nicks, which a schema without cellbroadcastd's levels is. The
 * caller frees the array with g_strfreev. */
static char **
get_level_nicks (GSettingsSchemaKey *key)
{
    g_autoptr (GVariant) range = NULL;
    g_autoptr (GVariant) inner = NULL;
    g_autoptr (GVariant) strv = NULL;
    const char **nicks;
    char **copy;
    guint i;

    range = g_settings_schema_key_get_range (key);
    if (range == NULL || !g_variant_is_of_type (range, G_VARIANT_TYPE ("(sv)")))
        return NULL;

    inner = g_variant_get_child_value (range, 1);
    if (!g_variant_is_of_type (inner, G_VARIANT_TYPE_VARIANT))
        return NULL;

    strv = g_variant_get_child_value (inner, 0);
    if (!g_variant_is_of_type (strv, G_VARIANT_TYPE_STRING_ARRAY))
        return NULL;

    nicks = g_variant_get_strv (strv, NULL);
    if (nicks == NULL)
        return NULL;

    /* the nicks belong to the variant, which is gone when this returns: copy them */
    copy = g_new0 (char *, g_strv_length ((char **) nicks) + 1);
    for (i = 0; nicks[i] != NULL; i++)
        copy[i] = g_strdup (nicks[i]);

    return copy;
}

/* the bit of a level, 0 when the schema does not have it */
static guint32
level_to_bit (char **nicks, const char *nick)
{
    guint i;

    for (i = 0; nicks[i] != NULL; i++) {
        if (g_strcmp0 (nicks[i], nick) == 0)
            return 1u << i;
    }

    return 0;
}

/* the row follows the key: a level is on when its bit is among the key's */
static void
update_row (CcAlertsPage *self, guint i)
{
    gboolean active;

    active = (g_settings_get_flags (self->settings, CBD_LEVELS_KEY) & self->rows[i].bit) != 0;

    self->updating = TRUE;
    adw_switch_row_set_active (self->rows[i].row, active);
    self->updating = FALSE;
}

/* the row was switched: the bit of its level is set or cleared in the key */
static void
on_row_active_changed (AdwSwitchRow *row, GParamSpec *pspec, CcAlertsPage *self)
{
    guint i;

    if (self->updating)
        return;

    for (i = 0; i < CBD_LEVEL_COUNT; i++) {
        guint32 flags;

        if (self->rows[i].row != row)
            continue;

        flags = g_settings_get_flags (self->settings, CBD_LEVELS_KEY);
        if (adw_switch_row_get_active (row))
            flags |= self->rows[i].bit;
        else
            flags &= ~self->rows[i].bit;

        g_settings_set_flags (self->settings, CBD_LEVELS_KEY, flags);

        return;
    }
}

/* the key changed elsewhere: the rows follow it */
static void
on_levels_changed (GSettings *settings, const char *key, CcAlertsPage *self)
{
    guint i;

    for (i = 0; i < CBD_LEVEL_COUNT; i++)
        update_row (self, i);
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

    gtk_widget_class_bind_template_child (widget_class, CcAlertsPage, extreme_row);
    gtk_widget_class_bind_template_child (widget_class, CcAlertsPage, severe_row);
    gtk_widget_class_bind_template_child (widget_class, CcAlertsPage, public_safety_row);
    gtk_widget_class_bind_template_child (widget_class, CcAlertsPage, amber_row);
    gtk_widget_class_bind_template_child (widget_class, CcAlertsPage, test_row);
}

static void
cc_alerts_page_init (CcAlertsPage *self)
{
    g_autoptr (GSettingsSchema) schema = NULL;
    g_autoptr (GSettingsSchemaKey) key = NULL;
    g_auto (GStrv) nicks = NULL;
    guint i;

    gtk_widget_init_template (GTK_WIDGET (self));

    self->rows[CBD_LEVEL_EXTREME].nick = "extreme";
    self->rows[CBD_LEVEL_EXTREME].row = self->extreme_row;
    self->rows[CBD_LEVEL_SEVERE].nick = "severe";
    self->rows[CBD_LEVEL_SEVERE].row = self->severe_row;
    self->rows[CBD_LEVEL_PUBLIC_SAFETY].nick = "public-safety";
    self->rows[CBD_LEVEL_PUBLIC_SAFETY].row = self->public_safety_row;
    self->rows[CBD_LEVEL_AMBER].nick = "amber";
    self->rows[CBD_LEVEL_AMBER].row = self->amber_row;
    self->rows[CBD_LEVEL_TEST].nick = "test";
    self->rows[CBD_LEVEL_TEST].row = self->test_row;

    schema = g_settings_schema_source_lookup (g_settings_schema_source_get_default (), CBD_SCHEMA, TRUE);
    if (schema == NULL)
        return;

    key = g_settings_schema_get_key (schema, CBD_LEVELS_KEY);
    if (key == NULL)
        return;

    nicks = get_level_nicks (key);
    if (nicks == NULL)
        return;

    self->settings = g_settings_new_full (schema, NULL, NULL);

    for (i = 0; i < CBD_LEVEL_COUNT; i++) {
        g_signal_connect (self->rows[i].row, "notify::active", G_CALLBACK (on_row_active_changed), self);

        self->rows[i].bit = level_to_bit (nicks, self->rows[i].nick);
        if (self->rows[i].bit == 0) {
            /* the schema does not have this level: its row goes */
            gtk_widget_set_visible (GTK_WIDGET (self->rows[i].row), FALSE);
            continue;
        }

        update_row (self, i);
    }

    g_signal_connect (self->settings, "changed::" CBD_LEVELS_KEY, G_CALLBACK (on_levels_changed), self);
}

CcAlertsPage *
cc_alerts_page_new (void)
{
    return g_object_new (CC_TYPE_ALERTS_PAGE, NULL);
}
