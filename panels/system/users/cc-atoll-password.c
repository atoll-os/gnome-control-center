/* -*- Mode: C; tab-width: 8; indent-tabs-mode: nil; c-basic-offset: 8 -*-
 *
 * Atoll: change the user's own lock-screen PIN or password through Atoll's helpers.
 *
 * GNOME's password dialog runs passwd(1), which refuses a four-digit PIN. Atoll ships two helpers instead:
 *
 *   pkexec /usr/libexec/atoll-set-own-password   stdin: current secret NUL new secret NUL
 *       checks the current secret through PAM, sets the new one, and records "pin N" or "password" for the lock
 *       screen. Exit 0 changed, 1 the current secret is wrong, 2 PAM refused, 3 a wrong call; pkexec itself exits
 *       126 or 127 when polkit refuses.
 *   /usr/libexec/atoll-keyring-rekey              stdin: new secret LF current secret LF
 *       gives the login keyring the new secret (exit 2: the keyring is locked).
 *
 * The order is the lock screen's own (shell-atoll/firstpin.js): the password first, then the keyring, so that a
 * refused change never touches the keyring.
 *
 * The CC_ATOLL_* environment variables replace the three programs, for the tests. They add no privilege: the
 * program they name is still run by the user's own pkexec, which asks polkit about exactly that path.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "config.h"

#include <string.h>

#include <glib/gi18n.h>

#include "cc-atoll-password.h"

#define HELPER_PATH "/usr/libexec/atoll-set-own-password"
#define REKEY_PATH "/usr/libexec/atoll-keyring-rekey"
#define PKEXEC "pkexec"

#define PIN_MIN 4
#define PIN_MAX 12
#define SECRET_MAX 127

G_DEFINE_QUARK (cc-atoll-password-error-quark, cc_atoll_password_error)

typedef struct {
    guint8 *data;
    gsize len;
} Secret;

typedef struct {
    Secret *helper_input;
    Secret *rekey_input;
    gboolean record_failed; /* the helper's exit 4: the password is set, the lock screen's record is not complete */
    GCancellable *cancellable;
} ChangeData;

static const char *
program (const char *variable, const char *fallback)
{
    const char *value = g_getenv (variable);

    return (value != NULL && *value != '\0') ? value : fallback;
}

static void
secret_free (Secret *secret)
{
    if (secret == NULL)
        return;
    explicit_bzero (secret->data, secret->len);
    g_free (secret->data);
    g_free (secret);
}

static GBytes *
secret_bytes (Secret *secret)
{
    return g_bytes_new_static (secret->data, secret->len);
}

static void
change_data_free (ChangeData *data)
{
    secret_free (data->helper_input);
    secret_free (data->rekey_input);
    g_clear_object (&data->cancellable);
    g_free (data);
}

gboolean
cc_atoll_password_available (void)
{
    return g_file_test (program ("CC_ATOLL_SET_OWN_PASSWORD", HELPER_PATH), G_FILE_TEST_IS_EXECUTABLE);
}

gboolean
cc_atoll_password_is_pin (const char *secret)
{
    gsize len = strlen (secret);

    if (len < PIN_MIN || len > PIN_MAX)
        return FALSE;

    for (gsize i = 0; i < len; i++) {
        if (!g_ascii_isdigit (secret[i]))
            return FALSE;
    }

    return TRUE;
}

gboolean
cc_atoll_password_too_long (const char *secret)
{
    return strlen (secret) > SECRET_MAX;
}

/* what a program said on stderr, cut to 200 characters, for a message */
static char *
stderr_text (GBytes *bytes)
{
    g_autofree char *text = NULL;
    gsize len;
    const char *data;

    if (bytes == NULL)
        return NULL;

    data = g_bytes_get_data (bytes, &len);
    if (data == NULL || len == 0)
        return NULL;
    text = g_utf8_make_valid (data, len);
    g_strstrip (text);
    if (*text == '\0')
        return NULL;
    if (g_utf8_strlen (text, -1) > 200)
        *g_utf8_offset_to_pointer (text, 200) = '\0';

    return g_steal_pointer (&text);
}

static int
exit_status_of (GSubprocess *process)
{
    return g_subprocess_get_if_exited (process) ? g_subprocess_get_exit_status (process) : -1;
}

static void
rekey_done_cb (GObject *source, GAsyncResult *result, gpointer user_data)
{
    g_autoptr(GTask) task = user_data;
    ChangeData *data = g_task_get_task_data (task);
    g_autoptr(GSubprocess) process = g_object_ref (G_SUBPROCESS (source));
    g_autoptr(GBytes) err_bytes = NULL;
    g_autoptr(GError) error = NULL;
    g_autofree char *text = NULL;
    int status;

    if (!g_subprocess_communicate_finish (process, result, NULL, &err_bytes, &error)) {
        g_task_return_new_error (task, CC_ATOLL_PASSWORD_ERROR, CC_ATOLL_PASSWORD_ERROR_KEYRING,
                                 _("The password was changed, but the login keyring could not be updated to it. "
                                   "It still opens with the old password."));
        g_warning ("atoll-keyring-rekey: %s", error->message);
        return;
    }

    status = exit_status_of (process);
    if (status == 0) {
        if (data->record_failed)
            g_task_return_new_error (task, CC_ATOLL_PASSWORD_ERROR, CC_ATOLL_PASSWORD_ERROR_RECORD,
                                     _("The password was changed, but the lock screen's record of it could not be "
                                       "completed. The lock screen may ask for it in a different form."));
        else
            g_task_return_boolean (task, TRUE);
        return;
    }

    text = stderr_text (err_bytes);
    g_warning ("atoll-keyring-rekey exited %d: %s", status, text ? text : "");

    if (status == 2)
        g_task_return_new_error (task, CC_ATOLL_PASSWORD_ERROR, CC_ATOLL_PASSWORD_ERROR_KEYRING,
                                 _("The password was changed, but the login keyring is locked and could not be "
                                   "updated to it. It still opens with the old password."));
    else
        g_task_return_new_error (task, CC_ATOLL_PASSWORD_ERROR, CC_ATOLL_PASSWORD_ERROR_KEYRING,
                                 _("The password was changed, but the login keyring could not be updated to it. "
                                   "It still opens with the old password."));
}

static void
helper_done_cb (GObject *source, GAsyncResult *result, gpointer user_data)
{
    g_autoptr(GTask) task = user_data;
    g_autoptr(GSubprocess) process = g_object_ref (G_SUBPROCESS (source));
    ChangeData *data = g_task_get_task_data (task);
    g_autoptr(GBytes) err_bytes = NULL;
    g_autoptr(GError) error = NULL;
    g_autofree char *text = NULL;
    int status;

    if (!g_subprocess_communicate_finish (process, result, NULL, &err_bytes, &error)) {
        g_task_return_new_error (task, CC_ATOLL_PASSWORD_ERROR, CC_ATOLL_PASSWORD_ERROR_FAILED, "%s",
                                 error->message);
        return;
    }

    status = exit_status_of (process);
    text = stderr_text (err_bytes);

    switch (status) {
    case 4:
        /* the new secret is set: the keyring must follow it all the same */
        data->record_failed = TRUE;
        g_warning ("atoll-set-own-password: the new secret is set, but its record could not be completed");
        G_GNUC_FALLTHROUGH;
    case 0: {
        g_autoptr(GError) spawn_error = NULL;
        const char *argv[] = { program ("CC_ATOLL_KEYRING_REKEY", REKEY_PATH), NULL };
        g_autoptr(GSubprocess) rekey = NULL;

        rekey = g_subprocess_newv (argv, G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDOUT_SILENCE
                                             | G_SUBPROCESS_FLAGS_STDERR_PIPE,
                                   &spawn_error);
        if (rekey == NULL) {
            g_warning ("atoll-keyring-rekey: %s", spawn_error->message);
            g_task_return_new_error (task, CC_ATOLL_PASSWORD_ERROR, CC_ATOLL_PASSWORD_ERROR_KEYRING,
                                     _("The password was changed, but the login keyring could not be updated to "
                                       "it. It still opens with the old password."));
            return;
        }
        /* the keyring is the last step and the password is changed already: never cancelled half way */
        {
            g_autoptr(GBytes) input = secret_bytes (data->rekey_input);

            g_subprocess_communicate_async (rekey, input, NULL, rekey_done_cb, g_steal_pointer (&task));
        }
        return;
    }
    case 1:
        g_task_return_new_error (task, CC_ATOLL_PASSWORD_ERROR, CC_ATOLL_PASSWORD_ERROR_WRONG_CURRENT, "%s",
                                 _("The current password is wrong."));
        return;
    case 126:
    case 127:
        g_task_return_new_error (task, CC_ATOLL_PASSWORD_ERROR, CC_ATOLL_PASSWORD_ERROR_NOT_ALLOWED, "%s",
                                 _("The system did not allow the change."));
        return;
    default:
        if (text != NULL)
            g_task_return_new_error (task, CC_ATOLL_PASSWORD_ERROR, CC_ATOLL_PASSWORD_ERROR_FAILED, "%s", text);
        else
            g_task_return_new_error (task, CC_ATOLL_PASSWORD_ERROR, CC_ATOLL_PASSWORD_ERROR_FAILED,
                                     _("The password helper failed with exit status %d."), status);
        return;
    }
}

static Secret *
secret_join (const char *first, char sep, const char *second)
{
    Secret *secret = g_new0 (Secret, 1);
    gsize a = strlen (first), b = strlen (second);

    secret->len = a + 1 + b + 1;
    secret->data = g_malloc (secret->len);
    memcpy (secret->data, first, a);
    secret->data[a] = sep;
    memcpy (secret->data + a + 1, second, b);
    secret->data[a + 1 + b] = sep;

    return secret;
}

void
cc_atoll_password_change_async (const char *current, const char *new_secret, GCancellable *cancellable,
                                GAsyncReadyCallback callback, gpointer user_data)
{
    g_autoptr(GTask) task = g_task_new (NULL, cancellable, callback, user_data);
    g_autoptr(GError) error = NULL;
    g_autoptr(GBytes) input = NULL;
    const char *argv[] = { program ("CC_ATOLL_PKEXEC", PKEXEC), program ("CC_ATOLL_SET_OWN_PASSWORD", HELPER_PATH),
                           NULL };
    ChangeData *data;
    g_autoptr(GSubprocess) process = NULL;

    g_task_set_source_tag (task, cc_atoll_password_change_async);

    /* the keyring helper reads lines: a line break would be a different secret */
    if (strchr (current, '\n') != NULL || strchr (new_secret, '\n') != NULL) {
        g_task_return_new_error (task, CC_ATOLL_PASSWORD_ERROR, CC_ATOLL_PASSWORD_ERROR_FAILED, "%s",
                                 _("A password cannot contain a line break."));
        return;
    }

    data = g_new0 (ChangeData, 1);
    /* current NUL new NUL; the keyring's lines are new LF current LF */
    data->helper_input = secret_join (current, '\0', new_secret);
    data->rekey_input = secret_join (new_secret, '\n', current);
    g_task_set_task_data (task, data, (GDestroyNotify) change_data_free);

    process = g_subprocess_newv (argv, G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDOUT_SILENCE
                                           | G_SUBPROCESS_FLAGS_STDERR_PIPE,
                                 &error);
    if (process == NULL) {
        g_task_return_new_error (task, CC_ATOLL_PASSWORD_ERROR, CC_ATOLL_PASSWORD_ERROR_FAILED, "%s",
                                 error->message);
        return;
    }

    input = secret_bytes (data->helper_input);
    g_subprocess_communicate_async (process, input, cancellable, helper_done_cb, g_steal_pointer (&task));
}

gboolean
cc_atoll_password_change_finish (GAsyncResult *result, GError **error)
{
    return g_task_propagate_boolean (G_TASK (result), error);
}
