/*
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of the
 * License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, see <http://www.gnu.org/licenses/>.
 */

#pragma once

#include <glib-object.h>

G_BEGIN_DECLS

/* Which role's sink WirePlumber wants the volume controls to change now: its metadata
 * "current.role-based.volume.control". GNOME Shell's slider and volume keys follow it, too. */
#define CC_TYPE_CONTROLLED_SINK (cc_controlled_sink_get_type ())
G_DECLARE_FINAL_TYPE (CcControlledSink, cc_controlled_sink, CC, CONTROLLED_SINK, GObject)

CcControlledSink *cc_controlled_sink_new (void);

/* Looks from now on, until the object is gone or PipeWire ends; "changed" says when there is another name */
void cc_controlled_sink_start (CcControlledSink *self);

/* The sink's name, NULL for the output itself */
const char *cc_controlled_sink_get_name (CcControlledSink *self);

G_END_DECLS
