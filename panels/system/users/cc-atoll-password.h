/* -*- Mode: C; tab-width: 8; indent-tabs-mode: nil; c-basic-offset: 8 -*-
 *
 * Atoll: change the user's own lock-screen PIN or password through Atoll's helpers.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

#define CC_ATOLL_PASSWORD_ERROR (cc_atoll_password_error_quark ())

typedef enum {
    CC_ATOLL_PASSWORD_ERROR_WRONG_CURRENT, /* the helper refused the current secret: nothing changed */
    CC_ATOLL_PASSWORD_ERROR_NOT_ALLOWED,   /* pkexec/polkit refused: nothing changed */
    CC_ATOLL_PASSWORD_ERROR_FAILED,        /* any other failure of the helper: nothing changed */
    CC_ATOLL_PASSWORD_ERROR_KEYRING,       /* the password IS changed, the login keyring is not */
    CC_ATOLL_PASSWORD_ERROR_RECORD,        /* the password IS changed and the keyring follows, the lock screen's record is incomplete */
} CcAtollPasswordError;

GQuark cc_atoll_password_error_quark (void);

/* Whether Atoll's helper is installed: only then the dialog changes its way. */
gboolean cc_atoll_password_available (void);

/* A PIN is 4 to 12 digits, as the helper decides it (anything else is a password). */
gboolean cc_atoll_password_is_pin (const char *secret);

/* The longest secret the helper takes, in bytes. */
gboolean cc_atoll_password_too_long (const char *secret);

void cc_atoll_password_change_async (const char *current, const char *new_secret, GCancellable *cancellable,
                                     GAsyncReadyCallback callback, gpointer user_data);

gboolean cc_atoll_password_change_finish (GAsyncResult *result, GError **error);

G_END_DECLS
