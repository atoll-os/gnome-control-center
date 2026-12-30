/*
 * The Sound panel's sliders for the vibration and for the ringtone's and the alarm's volume, on real PipeWire (see
 * test-sound-panel.sh).
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of the
 * License, or (at your option) any later version.
 */

#include "config.h"

#include <pulse/pulseaudio.h>

#include <adwaita.h>
#include <gvc-mixer-control.h>

#include "panels/sound/cc-device-combo-row.h"
#include "panels/sound/cc-sound-panel.h"
#include "panels/sound/cc-volume-slider.h"

#define MEDIA "input.loopback.sink.role.multimedia"
#define RINGTONE "input.loopback.sink.role.ringtone"
#define ALARM "input.loopback.sink.role.alarm"

static GtkWidget *window;
static CcSoundPanel *panel;

static gpointer
child (const char *name)
{
    return gtk_widget_get_template_child (GTK_WIDGET (panel), CC_TYPE_SOUND_PANEL, name);
}

static void
spin (guint ms)
{
    gint64 end = g_get_monotonic_time () + ms * 1000;

    while (g_get_monotonic_time () < end) {
        if (!g_main_context_iteration (NULL, FALSE))
            g_usleep (2000);
    }
}

/* until CONDITION holds, for 5 s at most */
#define wait_for(condition) \
    G_STMT_START { \
        for (int i = 0; i < 250 && !(condition); i++) \
            spin (20); \
        g_assert_true (condition); \
    } G_STMT_END

static char *
run (const char *command)
{
    g_autoptr (GError) error = NULL;
    char *out = NULL;
    int status;

    g_spawn_command_line_sync (command, &out, NULL, &status, &error);
    g_assert_no_error (error);
    g_assert_cmpint (status, ==, 0);

    return out;
}

static gboolean
sink_is_at (const char *sink, const char *volume)
{
    g_autofree char *command = g_strdup_printf ("pactl get-sink-volume %s", sink);
    g_autofree char *out = run (command);
    g_autofree char *wanted = g_strdup_printf (" %s ", volume);

    return strstr (out, wanted) != NULL;
}

/* how many sounds play, and that each has ROLE */
static guint
sounds (const char *role)
{
    g_autofree char *out = run ("pactl list sink-inputs");
    g_autofree char *wanted = g_strdup_printf ("media.role = \"%s\"", role);
    g_auto (GStrv) all = g_strsplit (out, "Sink Input #", -1);
    guint n = 0;

    for (guint i = 1; all[i] != NULL; i++) {
        g_assert_nonnull (strstr (all[i], wanted));
        n++;
    }

    return n;
}

/* the number of the sound that plays */
static int
sound_id (void)
{
    g_autofree char *out = run ("pactl list short sink-inputs");

    return atoi (out);
}

static GtkAdjustment *
adjustment (const char *slider)
{
    return GTK_ADJUSTMENT (gtk_widget_get_template_child (child (slider), CC_TYPE_VOLUME_SLIDER, "volume_adjustment"));
}

static int
percent (const char *slider)
{
    return (int) (gtk_adjustment_get_value (adjustment (slider)) * 100 / PA_VOLUME_NORM + 0.5);
}

static void
drag (const char *slider, int to)
{
    gtk_adjustment_set_value (adjustment (slider), PA_VOLUME_NORM * to / 100.0);
}

static void
test_rows (void)
{
    wait_for (gtk_widget_get_visible (child ("ringtone_volume_row")) && gtk_widget_get_visible (child ("alarm_volume_row")));
    g_assert_true (gtk_widget_get_visible (child ("role_volumes_group")));
    wait_for (percent ("ringtone_volume_slider") == 40 && percent ("alarm_volume_slider") == 40);

    /* the roles' sinks are no outputs to choose from */
    wait_for (cc_device_combo_row_get_device (child ("output_device_combo_row")) != NULL);
    g_assert_cmpuint (g_list_model_get_n_items (adw_combo_row_get_model (child ("output_device_combo_row"))), ==, 1);
}

static graphene_rect_t
place (GtkWidget *widget)
{
    graphene_rect_t bounds;

    g_assert_true (gtk_widget_get_mapped (widget));
    g_assert_true (gtk_widget_compute_bounds (widget, window, &bounds));

    return bounds;
}

/* the mode first, and a slider that can be used, in a phone's width and in large text, too */
static void
test_feedback (void)
{
    GtkSettings *settings = gtk_settings_get_default ();
    GtkWidget *value = child ("haptic_strength_value_label");
    int dpi;

    g_object_get (settings, "gtk-xft-dpi", &dpi, NULL);
    for (int i = 0; i < 2; i++) {
        spin (300);
        g_assert_cmpfloat (place (child ("sound_mode_row")).origin.y, <, place (child ("haptic_strength_row")).origin.y);
        g_assert_cmpfloat (place (child ("haptic_strength_row")).origin.y, <,
                           place (child ("output_device_combo_row")).origin.y);
        g_assert_cmpint (gtk_widget_get_width (window), ==, 360);
        g_assert_cmpfloat (place (gtk_widget_get_prev_sibling (value)).size.width, >, 180);
        g_object_set (settings, "gtk-xft-dpi", dpi * 3 / 2, NULL);
    }
    g_object_set (settings, "gtk-xft-dpi", dpi, NULL);
    spin (300);
}

/* the slider writes feedbackd's key and its label follows, and the key moves the slider */
static void
test_haptic_strength (void)
{
    g_autoptr (GSettings) feedbackd = g_settings_new ("org.sigxcpu.feedbackd");
    GtkRange *scale = GTK_RANGE (gtk_widget_get_prev_sibling (child ("haptic_strength_value_label")));
    GtkLabel *label = child ("haptic_strength_value_label");

    g_assert_cmpstr (gtk_label_get_text (label), ==, "100%");

    gtk_range_set_value (scale, 50);
    g_assert_cmpstr (gtk_label_get_text (label), ==, "50%");
    g_assert_cmpfloat_with_epsilon (g_settings_get_double (feedbackd, "max-haptic-strength"), 0.5, 0.001);

    g_settings_set_double (feedbackd, "max-haptic-strength", 0.25);
    wait_for (gtk_range_get_value (scale) == 25);
    g_assert_cmpstr (gtk_label_get_text (label), ==, "25%");

    /* 0.29 * 100 is a little less than 29 */
    g_settings_set_double (feedbackd, "max-haptic-strength", 0.29);
    wait_for (ABS (gtk_range_get_value (scale) - 29) < 0.01);
    g_assert_cmpstr (gtk_label_get_text (label), ==, "29%");

    g_settings_reset (feedbackd, "max-haptic-strength");
    wait_for (gtk_range_get_value (scale) == 100);
    g_assert_cmpstr (gtk_label_get_text (label), ==, "100%");
}

static void
test_volume_and_preview (void)
{
    int id;

    drag ("ringtone_volume_slider", 30);
    wait_for (sink_is_at (RINGTONE, "30%"));
    g_assert_true (sink_is_at (ALARM, "40%"));
    g_assert_true (sink_is_at ("speaker", "40%"));
    wait_for (sounds ("Ringtone") == 1);

    /* once, however long the slider is dragged */
    id = sound_id ();
    for (int to = 31; to < 40; to++) {
        drag ("ringtone_volume_slider", to);
        spin (20);
    }
    spin (300);
    g_assert_cmpuint (sounds ("Ringtone"), ==, 1);
    g_assert_cmpint (sound_id (), ==, id);

    /* the other volume's sound takes over at once */
    drag ("alarm_volume_slider", 70);
    spin (500);
    g_assert_cmpuint (sounds ("Alarm"), ==, 1);
    g_assert_true (sink_is_at (ALARM, "70%"));
    drag ("ringtone_volume_slider", 35);
    spin (500);
    g_assert_cmpuint (sounds ("Ringtone"), ==, 1);

    /* and it ends by itself */
    wait_for (sounds ("Ringtone") == 0);
    spin (300);
}

static void
test_changed_elsewhere (void)
{
    g_free (run ("pactl set-sink-volume " ALARM " 50%"));
    wait_for (percent ("alarm_volume_slider") == 50);
    spin (300);
    g_assert_cmpuint (sounds ("Alarm"), ==, 0);
}

static void
test_silent (void)
{
    g_autoptr (GSettings) feedbackd = g_settings_new ("org.sigxcpu.feedbackd");

    g_settings_set_string (feedbackd, "profile", "silent");
    drag ("ringtone_volume_slider", 60);
    wait_for (sink_is_at (RINGTONE, "60%"));
    spin (300);
    g_assert_cmpuint (sounds ("Ringtone"), ==, 0);

    drag ("alarm_volume_slider", 60);
    wait_for (sounds ("Alarm") == 1);
    wait_for (sounds ("Alarm") == 0);
    spin (300);
    g_settings_set_string (feedbackd, "profile", "full");
}

static void
test_panel_left (void)
{
    gint64 start;

    drag ("alarm_volume_slider", 55);
    wait_for (sounds ("Alarm") == 1);
    start = g_get_monotonic_time ();
    gtk_widget_set_visible (window, FALSE);
    wait_for (sounds ("Alarm") == 0);
    g_assert_cmpint (g_get_monotonic_time () - start, <, 600 * 1000);
    gtk_window_present (GTK_WINDOW (window));
}

/* what WirePlumber says the volume keys are for, "" for the output */
static void
control (const char *sink)
{
    g_autofree char *value = *sink ? g_strdup_printf ("{ \"name\": \"%s\" }", sink) : g_strdup ("{}");
    g_autofree char *command =
        g_strdup_printf ("pw-metadata 0 current.role-based.volume.control '%s' Spa:String:JSON", value);

    g_free (run (command));
    spin (300);
}

static void
test_output_slider (void)
{
    g_free (run ("pactl set-sink-volume speaker 100%"));
    g_free (run ("pactl set-sink-volume " MEDIA " 20%"));
    wait_for (percent ("output_volume_slider") == 100);

    /* the media volume, as the keys: the output stays as it is */
    control (MEDIA);
    g_assert_cmpint (percent ("output_volume_slider"), ==, 20);
    drag ("output_volume_slider", 25);
    wait_for (sink_is_at (MEDIA, "25%"));
    g_assert_true (sink_is_at ("speaker", "100%"));

    /* it rings, and the media volume can still be set */
    control (RINGTONE);
    g_assert_cmpint (percent ("output_volume_slider"), ==, 25);

    /* headphones, or a call */
    control ("");
    g_assert_cmpint (percent ("output_volume_slider"), ==, 100);
    control (RINGTONE);
    g_assert_cmpint (percent ("output_volume_slider"), ==, 100);

    /* the policy ends */
    control (MEDIA);
    g_assert_cmpint (percent ("output_volume_slider"), ==, 25);
    g_free (run ("sh -c \"pactl list short modules | grep role.multimedia | cut -f 1 | xargs pactl unload-module\""));
    wait_for (percent ("output_volume_slider") == 100);
}

static void
test_sinks_gone (void)
{
    g_free (run ("sh -c \"pactl list short modules | grep role.ringtone | cut -f 1 | xargs pactl unload-module\""));
    wait_for (!gtk_widget_get_visible (child ("ringtone_volume_row")));
    g_assert_true (gtk_widget_get_visible (child ("role_volumes_group")));

    g_free (run ("sh -c \"pactl list short modules | grep role.alarm | cut -f 1 | xargs pactl unload-module\""));
    wait_for (!gtk_widget_get_visible (child ("role_volumes_group")));
}

int
main (int argc, char **argv)
{
    g_test_init (&argc, &argv, NULL);
    adw_init ();

    panel = g_object_new (CC_TYPE_SOUND_PANEL, NULL);
    window = g_object_new (GTK_TYPE_WINDOW, "child", panel, "default-width", 360, "default-height", 1100, NULL);
    gtk_window_present (GTK_WINDOW (window));

    g_test_add_func ("/sound-panel/rows", test_rows);
    g_test_add_func ("/sound-panel/feedback", test_feedback);
    g_test_add_func ("/sound-panel/haptic-strength", test_haptic_strength);
    g_test_add_func ("/sound-panel/volume-and-preview", test_volume_and_preview);
    g_test_add_func ("/sound-panel/changed-elsewhere", test_changed_elsewhere);
    g_test_add_func ("/sound-panel/silent", test_silent);
    g_test_add_func ("/sound-panel/panel-left", test_panel_left);
    g_test_add_func ("/sound-panel/output-slider", test_output_slider);
    g_test_add_func ("/sound-panel/sinks-gone", test_sinks_gone);

    return g_test_run ();
}
