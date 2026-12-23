/*
 * Copyright (C) 2008 Red Hat, Inc.
 *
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

#include <libintl.h>
#include <pulse/pulseaudio.h>
#include <unistd.h>

#include <adwaita.h>
#include <glib/gi18n-lib.h>
#include <gsound.h>
#include <gvc-mixer-control.h>
#include <gvc-mixer-sink.h>

#include "cc-alert-chooser-page.h"
#include "cc-balance-slider.h"
#include "cc-controlled-sink.h"
#include "cc-device-combo-row.h"
#include "cc-fade-slider.h"
#include "cc-level-bar.h"
#include "cc-list-row.h"
#include "cc-output-test-window.h"
#include "cc-profile-combo-row.h"
#include "cc-sound-panel.h"
#include "cc-sound-resources.h"
#include "cc-subwoofer-slider.h"
#include "cc-volume-levels-page.h"
#include "cc-volume-slider.h"

/* WirePlumber's role-based policy gives a role a sink with a volume of its own (the names are
 * those of its media-role-nodes.conf). Without the sink there is no volume to set, and no row. */
typedef enum {
    ROLE_VOLUME_RINGTONE,
    ROLE_VOLUME_ALARM,
    N_ROLE_VOLUMES
} RoleVolume;

static const struct {
    const char *sink_name;
    const char *media_role;
    const char *event_id;
    const char *label;
} role_volumes[N_ROLE_VOLUMES] = {
    [ROLE_VOLUME_RINGTONE] = { "input.loopback.sink.role.ringtone", "Ringtone", "phone-incoming-call",
                               N_("Ringtone Volume") },
    [ROLE_VOLUME_ALARM] = { "input.loopback.sink.role.alarm", "Alarm", "alarm-clock-elapsed", N_("Alarm Volume") },
};

/* the policy's sink for everything else, with the media volume */
#define MEDIA_SINK_NAME "input.loopback.sink.role.multimedia"

struct _CcSoundPanel {
    CcPanel parent_instance;

    AdwPreferencesGroup *output_group;
    CcLevelBar *output_level_bar;
    CcDeviceComboRow *output_device_combo_row;
    CcProfileComboRow *output_profile_combo_row;
    CcVolumeSlider *output_volume_slider;
    CcBalanceSlider *balance_slider;
    AdwPreferencesRow *fade_row;
    CcFadeSlider *fade_slider;
    AdwPreferencesRow *subwoofer_row;
    CcSubwooferSlider *subwoofer_slider;
    AdwPreferencesGroup *output_no_devices_group;
    AdwPreferencesGroup *role_volumes_group;
    AdwPreferencesRow *role_volume_rows[N_ROLE_VOLUMES];
    CcVolumeSlider *role_volume_sliders[N_ROLE_VOLUMES];
    AdwPreferencesGroup *input_group;
    CcLevelBar *input_level_bar;
    CcDeviceComboRow *input_device_combo_row;
    CcProfileComboRow *input_profile_combo_row;
    CcVolumeSlider *input_volume_slider;
    AdwPreferencesGroup *input_no_devices_group;
    CcListRow *alert_sound_row;
    AdwSwitchRow *charging_sounds_row;
    AdwSwitchRow *lock_sounds_row;
    AdwPreferencesGroup *feedback_group;
    AdwComboRow *sound_mode_row;
    GtkWidget *haptic_strength_row;
    GtkAdjustment *haptic_strength_adjustment;
    GtkWidget *haptic_strength_value_label;

    GvcMixerControl *mixer_control;
    GSettings *sound_settings;
    GSettings *feedbackd_settings;
    CcControlledSink *controlled_sink;
    GvcMixerStream *media_stream;
    gboolean media_controlled;
    GSoundContext *sound_context;
    GCancellable *preview;
    RoleVolume preview_role;
    gboolean feedbackd_has_profile;
    gboolean feedbackd_has_haptic_strength;
};

CC_PANEL_REGISTER (CcSoundPanel, cc_sound_panel)

enum {
    PROP_0,
    PROP_PARAMETERS
};

#define KEY_SOUNDS_SCHEMA "org.gnome.desktop.sound"
#define KEY_FEEDBACKD_SCHEMA "org.sigxcpu.feedbackd"
#define KEY_FEEDBACKD_HAPTIC_STRENGTH "max-haptic-strength"
#define KEY_FEEDBACKD_PROFILE "profile"
#define KEY_ATOLL_SHELL_SCHEMA "org.gnome.shell.extensions.atoll"
#define KEY_ATOLL_SHELL_CHARGING_SOUNDS "charging-sounds"
#define KEY_ATOLL_SHELL_LOCK_SOUNDS "lock-sounds"

/* feedbackd's feedback level, the profile its theme is looked up in. The names are
 * feedbackd's own, the order is the combo row's: the profile sets an upper limit for
 * the profiles of the theme, so "full" is sound and vibration, "quiet" is vibration
 * only and "silent" is neither (the LED only). */
static const char *const sound_mode_profiles[] = { "full", "quiet", "silent", NULL };

static void
update_alert_sound_label (CcSoundPanel *self)
{
    const gchar *alert_name = get_selected_alert_display_name ();
    cc_list_row_set_secondary_label (self->alert_sound_row, alert_name);
}

static void
allow_amplified_changed_cb (CcSoundPanel *self)
{
    cc_volume_slider_set_is_amplified (self->output_volume_slider,
                                       g_settings_get_boolean (self->sound_settings, "allow-volume-above-100-percent"));
}

static void
set_output_stream (CcSoundPanel *self, GvcMixerStream *stream)
{
    GvcChannelMap *map = NULL;
    gboolean can_fade = FALSE, has_lfe = FALSE;

    /* The media volume may be apart from the output's, which is then not the user's to set. The
     * sliders are for the media volume while the volume keys and the shell's slider are. */
    if (stream != NULL && self->media_controlled && self->media_stream != NULL)
        stream = self->media_stream;

    cc_volume_slider_set_stream (self->output_volume_slider, stream, CC_STREAM_TYPE_OUTPUT);
    cc_level_bar_set_stream (self->output_level_bar, stream, CC_STREAM_TYPE_OUTPUT);

    if (stream != NULL) {
        map = (GvcChannelMap *) gvc_mixer_stream_get_channel_map (stream);
        can_fade = gvc_channel_map_can_fade (map);
        has_lfe = gvc_channel_map_has_lfe (map);
    }
    cc_fade_slider_set_channel_map (self->fade_slider, map);
    cc_balance_slider_set_channel_map (self->balance_slider, map);
    cc_subwoofer_slider_set_channel_map (self->subwoofer_slider, map);

    gtk_widget_set_visible (GTK_WIDGET (self->fade_row), can_fade);
    gtk_widget_set_visible (GTK_WIDGET (self->subwoofer_row), has_lfe);
}

static void
set_input_stream (CcSoundPanel *self, GvcMixerStream *stream)
{
    cc_volume_slider_set_stream (self->input_volume_slider, stream, CC_STREAM_TYPE_INPUT);
    cc_level_bar_set_stream (self->input_level_bar, stream, CC_STREAM_TYPE_INPUT);
}

static void
output_device_update_cb (CcSoundPanel *self, guint id)
{
    GvcMixerUIDevice *device;
    gboolean has_multi_profiles;
    GvcMixerStream *stream = NULL;

    device = cc_device_combo_row_get_device (self->output_device_combo_row);

    gtk_widget_set_visible (GTK_WIDGET (self->output_group), device != NULL);
    gtk_widget_set_visible (GTK_WIDGET (self->output_no_devices_group), device == NULL);

    cc_profile_combo_row_set_device (self->output_profile_combo_row, self->mixer_control, device);
    has_multi_profiles = (cc_profile_combo_row_get_profile_count (self->output_profile_combo_row) > 1);
    gtk_widget_set_visible (GTK_WIDGET (self->output_profile_combo_row), has_multi_profiles);

    if (device)
        stream = gvc_mixer_control_get_stream_from_device (self->mixer_control, device);

    set_output_stream (self, stream);
}

static void
input_device_update_cb (CcSoundPanel *self, guint id)
{
    GvcMixerUIDevice *device;
    gboolean has_multi_profiles;
    GvcMixerStream *stream = NULL;

    device = cc_device_combo_row_get_device (self->input_device_combo_row);

    gtk_widget_set_visible (GTK_WIDGET (self->input_group), device != NULL);
    gtk_widget_set_visible (GTK_WIDGET (self->input_no_devices_group), device == NULL);

    cc_profile_combo_row_set_device (self->input_profile_combo_row, self->mixer_control, device);
    has_multi_profiles = (cc_profile_combo_row_get_profile_count (self->input_profile_combo_row) > 1);
    gtk_widget_set_visible (GTK_WIDGET (self->input_profile_combo_row), has_multi_profiles);

    if (device)
        stream = gvc_mixer_control_get_stream_from_device (self->mixer_control, device);

    set_input_stream (self, stream);
}

static void
controlled_sink_changed_cb (CcSoundPanel *self)
{
    const char *name = cc_controlled_sink_get_name (self->controlled_sink);

    /* While it rings the keys are for the ringtone, which has a slider of its own here */
    for (guint i = 0; i < N_ROLE_VOLUMES; i++) {
        if (g_strcmp0 (name, role_volumes[i].sink_name) == 0)
            return;
    }

    self->media_controlled = g_strcmp0 (name, MEDIA_SINK_NAME) == 0;
    output_device_update_cb (self, 0);
}

static void
set_role_volume_stream (CcSoundPanel *self, RoleVolume role, GvcMixerStream *stream)
{
    gboolean any = FALSE;

    cc_volume_slider_set_stream (self->role_volume_sliders[role], stream, CC_STREAM_TYPE_OUTPUT);
    gtk_widget_set_visible (GTK_WIDGET (self->role_volume_rows[role]), stream != NULL);

    for (guint i = 0; i < N_ROLE_VOLUMES; i++)
        any = any || cc_volume_slider_get_stream (self->role_volume_sliders[i]) != NULL;
    gtk_widget_set_visible (GTK_WIDGET (self->role_volumes_group), any);
}

static void
stream_added_cb (CcSoundPanel *self, guint id)
{
    GvcMixerStream *stream = gvc_mixer_control_lookup_stream_id (self->mixer_control, id);

    if (!GVC_IS_MIXER_SINK (stream))
        return;

    if (g_strcmp0 (gvc_mixer_stream_get_name (stream), MEDIA_SINK_NAME) == 0) {
        g_set_object (&self->media_stream, stream);
        cc_controlled_sink_start (self->controlled_sink);
        output_device_update_cb (self, 0);
    }

    for (guint i = 0; i < N_ROLE_VOLUMES; i++) {
        if (g_strcmp0 (gvc_mixer_stream_get_name (stream), role_volumes[i].sink_name) == 0)
            set_role_volume_stream (self, i, stream);
    }
}

static void
stream_removed_cb (CcSoundPanel *self, guint id)
{
    if (self->media_stream != NULL && gvc_mixer_stream_get_id (self->media_stream) == id) {
        g_clear_object (&self->media_stream);
        output_device_update_cb (self, 0);
    }

    for (guint i = 0; i < N_ROLE_VOLUMES; i++) {
        GvcMixerStream *stream = cc_volume_slider_get_stream (self->role_volume_sliders[i]);

        if (stream != NULL && gvc_mixer_stream_get_id (stream) == id)
            set_role_volume_stream (self, i, NULL);
    }
}

static void
preview_finished_cb (GObject *object, GAsyncResult *result, gpointer data)
{
    g_autoptr (CcSoundPanel) self = data;
    g_autoptr (GError) error = NULL;

    if (!gsound_context_play_full_finish (GSOUND_CONTEXT (object), result, &error)
        && !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
        g_warning ("Failed to play the sound for a volume: %s", error->message);

    /* the other volume's may play by now */
    if (g_task_get_cancellable (G_TASK (result)) == self->preview)
        g_clear_object (&self->preview);
}

static gboolean
phone_is_silent (CcSoundPanel *self)
{
    g_autofree char *profile = NULL;

    if (!self->feedbackd_has_profile)
        return FALSE;

    profile = g_settings_get_string (self->feedbackd_settings, KEY_FEEDBACKD_PROFILE);
    return g_strcmp0 (profile, "full") != 0;
}

/* The sound the volume is for, with its role, so it plays through the sink that is being set.
 * It is not started again while it plays: the slider changes it as it is heard. */
static void
role_volume_set_cb (CcSoundPanel *self, CcVolumeSlider *slider)
{
    g_autoptr (GError) error = NULL;
    g_autofree char *theme = NULL;
    RoleVolume role = slider == self->role_volume_sliders[ROLE_VOLUME_ALARM] ? ROLE_VOLUME_ALARM : ROLE_VOLUME_RINGTONE;

    if (self->preview != NULL && self->preview_role == role)
        return;

    g_cancellable_cancel (self->preview);
    g_clear_object (&self->preview);

    /* a phone on silent does not ring here either; an alarm does */
    if (role == ROLE_VOLUME_RINGTONE && phone_is_silent (self))
        return;

    if (self->sound_context == NULL)
        self->sound_context = gsound_context_new (NULL, &error);
    if (self->sound_context == NULL) {
        g_warning ("Failed to make sound context: %s", error->message);
        return;
    }

    theme = g_settings_get_string (self->sound_settings, "theme-name");
    self->preview = g_cancellable_new ();
    self->preview_role = role;
    gsound_context_play_full (self->sound_context, self->preview, preview_finished_cb, g_object_ref (self),
                              GSOUND_ATTR_MEDIA_ROLE, role_volumes[role].media_role,
                              GSOUND_ATTR_EVENT_ID, role_volumes[role].event_id,
                              GSOUND_ATTR_CANBERRA_XDG_THEME_NAME, theme,
                              GSOUND_ATTR_CANBERRA_ENABLE, "1", NULL);
}

static void
test_output_configuration_button_clicked_cb (CcSoundPanel *self)
{
    GvcMixerUIDevice *device;
    GvcMixerStream *stream = NULL;
    CcOutputTestWindow *window;

    device = cc_device_combo_row_get_device (self->output_device_combo_row);
    if (device != NULL)
        stream = gvc_mixer_control_get_stream_from_device (self->mixer_control, device);

    window = cc_output_test_window_new (stream);
    adw_dialog_present (ADW_DIALOG (window), GTK_WIDGET (self));
}

static void
volume_levels_activated_cb (CcSoundPanel *self)
{
    CcVolumeLevelsPage *volume_levels;

    volume_levels = cc_volume_levels_page_new (self->mixer_control);

    cc_panel_push_subpage (CC_PANEL (self), ADW_NAVIGATION_PAGE (volume_levels));
}

static void
alert_sound_activated_cb (CcSoundPanel *self)
{
    AdwNavigationPage *page;

    page = ADW_NAVIGATION_PAGE (cc_alert_chooser_page_new ());

    g_signal_connect_object (page, "hiding", G_CALLBACK (update_alert_sound_label), self, G_CONNECT_SWAPPED);

    cc_panel_push_subpage (CC_PANEL (self), page);
}

/* feedbackd's haptic strength is a 0…1 double, the slider a 0…100 percentage */
static gboolean
haptic_strength_get (GValue *value, GVariant *variant, gpointer data)
{
    g_value_set_double (value, g_variant_get_double (variant) * 100.0);
    return TRUE;
}

static GVariant *
haptic_strength_set (const GValue *value, const GVariantType *type, gpointer data)
{
    return g_variant_new_double (g_value_get_double (value) / 100.0);
}

static void
haptic_strength_changed_cb (GtkAdjustment *adjustment, gpointer data)
{
    CcSoundPanel *self = data;
    g_autofree char *text = NULL;

    text = g_strdup_printf (C_("haptic strength", "%d%%"), (int) gtk_adjustment_get_value (adjustment));
    gtk_label_set_text (GTK_LABEL (self->haptic_strength_value_label), text);
}

/* feedbackd is not on every desktop, and its schema is not on every system that has it:
 * without the schema there is no key to write, so the row stays hidden */
static GSettings *
create_feedbackd_settings (gboolean *has_profile, gboolean *has_haptic_strength)
{
    GSettingsSchemaSource *source;
    GSettingsSchema *schema;
    GSettings *settings = NULL;

    *has_profile = FALSE;
    *has_haptic_strength = FALSE;

    source = g_settings_schema_source_get_default ();
    if (source == NULL)
        return NULL;

    schema = g_settings_schema_source_lookup (source, KEY_FEEDBACKD_SCHEMA, TRUE);
    if (schema != NULL) {
        *has_profile = g_settings_schema_has_key (schema, KEY_FEEDBACKD_PROFILE);
        *has_haptic_strength = g_settings_schema_has_key (schema, KEY_FEEDBACKD_HAPTIC_STRENGTH);
        if (*has_profile || *has_haptic_strength)
            settings = g_settings_new_full (schema, NULL, NULL);
        g_settings_schema_unref (schema);
    }

    return settings;
}

/* Atoll's shell extension plays the lock sounds and turns the charger's off. Its schema is not on
 * every system, and an older one lacks the keys: a row without its key stays hidden */
static void
bind_atoll_shell_switch (GSettingsSchema *schema, GSettings *settings, const char *key, AdwSwitchRow *row)
{
    if (!g_settings_schema_has_key (schema, key))
        return;

    g_settings_bind (settings, key, row, "active", G_SETTINGS_BIND_DEFAULT);
    gtk_widget_set_visible (GTK_WIDGET (row), TRUE);
}

static void
setup_atoll_shell_rows (CcSoundPanel *self)
{
    GSettingsSchemaSource *source;
    g_autoptr (GSettingsSchema) schema = NULL;
    g_autoptr (GSettings) settings = NULL;

    source = g_settings_schema_source_get_default ();
    if (source == NULL)
        return;

    schema = g_settings_schema_source_lookup (source, KEY_ATOLL_SHELL_SCHEMA, TRUE);
    if (schema == NULL)
        return;

    settings = g_settings_new_full (schema, NULL, NULL);
    bind_atoll_shell_switch (schema, settings, KEY_ATOLL_SHELL_CHARGING_SOUNDS, self->charging_sounds_row);
    bind_atoll_shell_switch (schema, settings, KEY_ATOLL_SHELL_LOCK_SOUNDS, self->lock_sounds_row);
}

/* the profile as the combo row's index, GTK_INVALID_LIST_POSITION for a profile the
 * row does not know (feedbackd may add one) */
static guint
sound_mode_profile_to_index (const char *profile)
{
    guint i;

    for (i = 0; sound_mode_profiles[i] != NULL; i++) {
        if (g_strcmp0 (sound_mode_profiles[i], profile) == 0)
            return i;
    }

    return GTK_INVALID_LIST_POSITION;
}

/* the combo row's index as the profile, NULL for an index the row does not know */
static const char *
sound_mode_index_to_profile (guint index)
{
    guint i;

    for (i = 0; sound_mode_profiles[i] != NULL; i++) {
        if (i == index)
            return sound_mode_profiles[i];
    }

    return NULL;
}

static void
sound_mode_changed_cb (CcSoundPanel *self)
{
    g_autofree char *current = NULL;
    const char *profile;

    profile = sound_mode_index_to_profile (adw_combo_row_get_selected (self->sound_mode_row));
    if (profile == NULL)
        return;

    /* the row follows the profile, so writing it back would be a change of nothing */
    current = g_settings_get_string (self->feedbackd_settings, KEY_FEEDBACKD_PROFILE);
    if (g_strcmp0 (current, profile) == 0)
        return;

    g_settings_set_string (self->feedbackd_settings, KEY_FEEDBACKD_PROFILE, profile);
}

/* the profile changed elsewhere (the shell's ringer sets it): the row follows */
static void
sound_mode_profile_changed_cb (CcSoundPanel *self)
{
    g_autofree char *profile = NULL;
    guint index;

    profile = g_settings_get_string (self->feedbackd_settings, KEY_FEEDBACKD_PROFILE);
    index = sound_mode_profile_to_index (profile);
    if (index == GTK_INVALID_LIST_POSITION)
        return;

    if (adw_combo_row_get_selected (self->sound_mode_row) != index)
        adw_combo_row_set_selected (self->sound_mode_row, index);
}

static const char *
cc_sound_panel_get_help_uri (CcPanel *panel)
{
    return "help:gnome-help/media#sound";
}

static void
cc_sound_panel_unmap (GtkWidget *widget)
{
    CcSoundPanel *self = CC_SOUND_PANEL (widget);

    g_cancellable_cancel (self->preview);

    GTK_WIDGET_CLASS (cc_sound_panel_parent_class)->unmap (widget);
}

static void
cc_sound_panel_finalize (GObject *object)
{
    CcSoundPanel *self = CC_SOUND_PANEL (object);

    g_clear_object (&self->mixer_control);
    g_clear_object (&self->media_stream);
    g_clear_object (&self->controlled_sink);
    g_clear_object (&self->sound_settings);
    g_clear_object (&self->feedbackd_settings);
    g_clear_object (&self->sound_context);

    G_OBJECT_CLASS (cc_sound_panel_parent_class)->finalize (object);
}

static void
cc_sound_panel_class_init (CcSoundPanelClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS (klass);
    GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);
    CcPanelClass *panel_class = CC_PANEL_CLASS (klass);

    panel_class->get_help_uri = cc_sound_panel_get_help_uri;

    object_class->finalize = cc_sound_panel_finalize;
    widget_class->unmap = cc_sound_panel_unmap;

    gtk_widget_class_set_template_from_resource (widget_class, "/org/gnome/control-center/sound/cc-sound-panel.ui");

    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, output_group);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, output_level_bar);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, output_device_combo_row);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, output_profile_combo_row);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, output_volume_slider);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, balance_slider);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, fade_row);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, fade_slider);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, subwoofer_row);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, subwoofer_slider);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, output_no_devices_group);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, role_volumes_group);
    gtk_widget_class_bind_template_child_full (widget_class, "ringtone_volume_row", FALSE,
                                               G_STRUCT_OFFSET (CcSoundPanel, role_volume_rows[ROLE_VOLUME_RINGTONE]));
    gtk_widget_class_bind_template_child_full (widget_class, "ringtone_volume_slider", FALSE,
                                               G_STRUCT_OFFSET (CcSoundPanel, role_volume_sliders[ROLE_VOLUME_RINGTONE]));
    gtk_widget_class_bind_template_child_full (widget_class, "alarm_volume_row", FALSE,
                                               G_STRUCT_OFFSET (CcSoundPanel, role_volume_rows[ROLE_VOLUME_ALARM]));
    gtk_widget_class_bind_template_child_full (widget_class, "alarm_volume_slider", FALSE,
                                               G_STRUCT_OFFSET (CcSoundPanel, role_volume_sliders[ROLE_VOLUME_ALARM]));
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, input_group);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, input_level_bar);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, input_device_combo_row);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, input_profile_combo_row);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, input_volume_slider);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, input_no_devices_group);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, alert_sound_row);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, charging_sounds_row);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, lock_sounds_row);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, feedback_group);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, sound_mode_row);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, haptic_strength_row);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, haptic_strength_adjustment);
    gtk_widget_class_bind_template_child (widget_class, CcSoundPanel, haptic_strength_value_label);

    gtk_widget_class_bind_template_callback (widget_class, test_output_configuration_button_clicked_cb);
    gtk_widget_class_bind_template_callback (widget_class, volume_levels_activated_cb);
    gtk_widget_class_bind_template_callback (widget_class, alert_sound_activated_cb);
    gtk_widget_class_bind_template_callback (widget_class, sound_mode_changed_cb);
    gtk_widget_class_bind_template_callback (widget_class, role_volume_set_cb);

    g_type_ensure (CC_TYPE_BALANCE_SLIDER);
    g_type_ensure (CC_TYPE_DEVICE_COMBO_ROW);
    g_type_ensure (CC_TYPE_FADE_SLIDER);
    g_type_ensure (CC_TYPE_LEVEL_BAR);
    g_type_ensure (CC_TYPE_PROFILE_COMBO_ROW);
    g_type_ensure (CC_TYPE_SUBWOOFER_SLIDER);
    g_type_ensure (CC_TYPE_VOLUME_SLIDER);
    g_type_ensure (CC_TYPE_LIST_ROW);
}

static void
cc_sound_panel_init (CcSoundPanel *self)
{
    g_resources_register (cc_sound_get_resource ());

    gtk_widget_init_template (GTK_WIDGET (self));

    self->sound_settings = g_settings_new (KEY_SOUNDS_SCHEMA);
    g_signal_connect_object (self->sound_settings, "changed::allow-volume-above-100-percent",
                             G_CALLBACK (allow_amplified_changed_cb), self, G_CONNECT_SWAPPED);
    allow_amplified_changed_cb (self);

    self->feedbackd_settings =
        create_feedbackd_settings (&self->feedbackd_has_profile, &self->feedbackd_has_haptic_strength);

    if (self->feedbackd_has_profile) {
        g_signal_connect_object (self->feedbackd_settings, "changed::" KEY_FEEDBACKD_PROFILE,
                                 G_CALLBACK (sound_mode_profile_changed_cb), self, G_CONNECT_SWAPPED);
        sound_mode_profile_changed_cb (self);
        gtk_widget_set_visible (GTK_WIDGET (self->sound_mode_row), TRUE);
    }

    if (self->feedbackd_has_haptic_strength) {
        g_settings_bind_with_mapping (self->feedbackd_settings, KEY_FEEDBACKD_HAPTIC_STRENGTH,
                                      self->haptic_strength_adjustment, "value", G_SETTINGS_BIND_DEFAULT,
                                      haptic_strength_get, haptic_strength_set, NULL, NULL);
        g_signal_connect_object (self->haptic_strength_adjustment, "value-changed",
                                 G_CALLBACK (haptic_strength_changed_cb), self, G_CONNECT_SWAPPED);
        haptic_strength_changed_cb (self->haptic_strength_adjustment, self);
        gtk_widget_set_visible (self->haptic_strength_row, TRUE);
    }

    gtk_widget_set_visible (GTK_WIDGET (self->feedback_group),
                            self->feedbackd_has_profile || self->feedbackd_has_haptic_strength);

    setup_atoll_shell_rows (self);

    self->controlled_sink = cc_controlled_sink_new ();
    g_signal_connect_object (self->controlled_sink, "changed", G_CALLBACK (controlled_sink_changed_cb), self,
                             G_CONNECT_SWAPPED);

    self->mixer_control = gvc_mixer_control_new ("GNOME Settings");

    cc_volume_slider_set_mixer_control (self->input_volume_slider, self->mixer_control);
    cc_volume_slider_set_mixer_control (self->output_volume_slider, self->mixer_control);
    cc_subwoofer_slider_set_mixer_control (self->subwoofer_slider, self->mixer_control);
    for (guint i = 0; i < N_ROLE_VOLUMES; i++) {
        cc_volume_slider_set_mixer_control (self->role_volume_sliders[i], self->mixer_control);
        cc_volume_slider_set_label (self->role_volume_sliders[i], _(role_volumes[i].label));
    }
    cc_device_combo_row_set_mixer_control (self->input_device_combo_row, self->mixer_control, FALSE);
    cc_device_combo_row_set_mixer_control (self->output_device_combo_row, self->mixer_control, TRUE);

    g_signal_connect_object (self->mixer_control, "active-input-update", G_CALLBACK (input_device_update_cb), self,
                             G_CONNECT_SWAPPED);
    g_signal_connect_object (self->mixer_control, "active-output-update", G_CALLBACK (output_device_update_cb), self,
                             G_CONNECT_SWAPPED);

    g_signal_connect_object (self->mixer_control, "stream-added", G_CALLBACK (stream_added_cb), self, G_CONNECT_SWAPPED);
    g_signal_connect_object (self->mixer_control, "stream-removed", G_CALLBACK (stream_removed_cb), self,
                             G_CONNECT_SWAPPED);

    gvc_mixer_control_open (self->mixer_control);

    update_alert_sound_label (self);
}
