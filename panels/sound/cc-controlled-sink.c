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

#include "config.h"

#include <gio/gio.h>

#include "cc-controlled-sink.h"

#define KEY "current.role-based.volume.control"

struct _CcControlledSink {
    GObject parent_instance;

    GSubprocess *process;
    GCancellable *cancellable;
    char *name;
};

G_DEFINE_FINAL_TYPE (CcControlledSink, cc_controlled_sink, G_TYPE_OBJECT)

enum {
    CHANGED,
    LAST_SIGNAL
};

static guint signals[LAST_SIGNAL] = { 0 };

static void
set_name (CcControlledSink *self, const char *name)
{
    if (g_set_str (&self->name, name))
        g_signal_emit (self, signals[CHANGED], 0);
}

static void
stop (CcControlledSink *self)
{
    g_cancellable_cancel (self->cancellable);
    g_clear_object (&self->cancellable);
    if (self->process != NULL)
        g_subprocess_force_exit (self->process);
    g_clear_object (&self->process);
}

/* a line of "pw-metadata -m": update: id:0 key:'KEY' value:'{"name":"…"}' type:'Spa:String:JSON' */
static void
parse_line (CcControlledSink *self, const char *line)
{
    g_autoptr (GRegex) regex = NULL;
    g_autoptr (GMatchInfo) match = NULL;
    g_autofree char *name = NULL;

    if (g_str_has_prefix (line, "remove: id:0 ") && (strstr (line, "all keys") || strstr (line, "key:'" KEY "'"))) {
        set_name (self, NULL);
        return;
    }

    if (!g_str_has_prefix (line, "update: id:0 key:'" KEY "' "))
        return;

    regex = g_regex_new ("\"name\"\\s*:\\s*\"([^\"]+)\"", G_REGEX_DEFAULT, G_REGEX_MATCH_DEFAULT, NULL);
    if (g_regex_match (regex, line, G_REGEX_MATCH_DEFAULT, &match))
        name = g_match_info_fetch (match, 1);
    set_name (self, name);
}

static void
line_read_cb (GObject *object, GAsyncResult *result, gpointer data)
{
    GDataInputStream *lines = G_DATA_INPUT_STREAM (object);
    CcControlledSink *self = data;
    g_autofree char *line = NULL;
    g_autoptr (GError) error = NULL;

    line = g_data_input_stream_read_line_finish_utf8 (lines, result, NULL, &error);
    if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
        return;

    if (line == NULL) {
        /* PipeWire ended, or it was never there */
        stop (self);
        set_name (self, NULL);
        return;
    }

    g_data_input_stream_read_line_async (lines, G_PRIORITY_DEFAULT, self->cancellable, line_read_cb, self);
    parse_line (self, line);
}

static void
cc_controlled_sink_finalize (GObject *object)
{
    CcControlledSink *self = CC_CONTROLLED_SINK (object);

    stop (self);
    g_free (self->name);

    G_OBJECT_CLASS (cc_controlled_sink_parent_class)->finalize (object);
}

static void
cc_controlled_sink_class_init (CcControlledSinkClass *klass)
{
    G_OBJECT_CLASS (klass)->finalize = cc_controlled_sink_finalize;

    signals[CHANGED] = g_signal_new ("changed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL,
                                     G_TYPE_NONE, 0);
}

static void
cc_controlled_sink_init (CcControlledSink *self)
{
}

CcControlledSink *
cc_controlled_sink_new (void)
{
    return g_object_new (CC_TYPE_CONTROLLED_SINK, NULL);
}

void
cc_controlled_sink_start (CcControlledSink *self)
{
    g_autoptr (GDataInputStream) lines = NULL;
    g_autoptr (GError) error = NULL;

    g_return_if_fail (CC_IS_CONTROLLED_SINK (self));

    if (self->process != NULL)
        return;

    /* setpriv: the kernel ends it with Settings, however that ends */
    self->process = g_subprocess_new (G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, &error,
                                      "setpriv", "--pdeathsig", "KILL", "pw-metadata", "-m", "0", KEY, NULL);
    if (self->process == NULL) {
        g_debug ("The output's volume alone: %s", error->message);
        return;
    }

    self->cancellable = g_cancellable_new ();
    lines = g_data_input_stream_new (g_subprocess_get_stdout_pipe (self->process));
    g_data_input_stream_read_line_async (lines, G_PRIORITY_DEFAULT, self->cancellable, line_read_cb, self);
}

const char *
cc_controlled_sink_get_name (CcControlledSink *self)
{
    g_return_val_if_fail (CC_IS_CONTROLLED_SINK (self), NULL);

    return self->name;
}
