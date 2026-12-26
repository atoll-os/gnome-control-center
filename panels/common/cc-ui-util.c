/* -*- Mode: C; tab-width: 2; indent-tabs-mode: nil; c-basic-offset: 2 -*-
 *
 * Copyright (C) 2024 Adrien Plazas <aplazas@gnome.org>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, see <http://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "cc-ui-util.h"

gboolean
cc_util_keynav_propagate_vertical (GtkWidget *self, GtkDirectionType direction)
{
    GtkWidget *root = GTK_WIDGET (gtk_widget_get_root (self));

    if (root == NULL)
        return FALSE;

    switch (direction) {
    case GTK_DIR_UP:
        return gtk_widget_child_focus (root, GTK_DIR_TAB_BACKWARD);
    case GTK_DIR_DOWN:
        return gtk_widget_child_focus (root, GTK_DIR_TAB_FORWARD);
    default:
        return FALSE;
    }
}

gboolean
cc_util_keynav_propagate_up (GtkWidget *self, GtkDirectionType direction)
{
    GtkWidget *root = GTK_WIDGET (gtk_widget_get_root (self));

    if (root == NULL)
        return FALSE;

    switch (direction) {
    case GTK_DIR_UP:
        return gtk_widget_child_focus (root, GTK_DIR_TAB_BACKWARD);
    default:
        return FALSE;
    }
}

/**
 * cc_util_update_touch_dialogs:
 * @content: what a window has inside of it
 * @dialogs: the dialogs that are open in this window
 *
 * Priel's class "priel-touch" makes the buttons in a header bar larger for a
 * finger. The dialogs are not inside of the content that has it, so each of
 * them gets it, or loses it, as the content does.
 */
void
cc_util_update_touch_dialogs (GtkWidget *content, GListModel *dialogs)
{
    gboolean touch = gtk_widget_has_css_class (content, "priel-touch");

    for (guint i = 0; i < g_list_model_get_n_items (dialogs); i++) {
        g_autoptr(GtkWidget) dialog = g_list_model_get_item (dialogs, i);

        if (touch)
            gtk_widget_add_css_class (dialog, "priel-touch");
        else
            gtk_widget_remove_css_class (dialog, "priel-touch");
    }
}
