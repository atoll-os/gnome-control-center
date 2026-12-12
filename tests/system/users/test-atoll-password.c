/* Atoll: cc-atoll-password runs the helper through pkexec with the two NUL-terminated secrets and then the keyring
 * helper with two lines, and runs the keyring helper only after the password helper succeeded. Fake programs
 * (named by the CC_ATOLL_* variables) record what they receive. */

#include "config.h"

#include <string.h>

#include <glib.h>
#include <glib/gstdio.h>

#include "cc-atoll-password.h"

static char *dir;

static void
write_script (const char *name, const char *body)
{
    g_autofree char *path = g_build_filename (dir, name, NULL);
    g_autofree char *text = g_strdup_printf ("#!/bin/sh\n%s\n", body);

    g_assert_true (g_file_set_contents (path, text, -1, NULL));
    g_assert_cmpint (g_chmod (path, 0755), ==, 0);
}

static char *
path_of (const char *name)
{
    return g_build_filename (dir, name, NULL);
}

static char *
read_file (const char *name, gsize *len)
{
    g_autofree char *path = path_of (name);
    char *contents = NULL;

    if (!g_file_get_contents (path, &contents, len, NULL))
        return NULL;
    return contents;
}

static void
reset (const char *helper_status)
{
    static const char *files[] = { "helper.in", "rekey.in", "calls" };

    for (guint i = 0; i < G_N_ELEMENTS (files); i++) {
        g_autofree char *p = path_of (files[i]);
        g_unlink (p);
    }
    g_setenv ("CC_TEST_DIR", dir, TRUE);
    g_setenv ("CC_TEST_HELPER_STATUS", helper_status, TRUE);
    g_unsetenv ("CC_TEST_REKEY_STATUS");
}

static void
done_cb (GObject *source, GAsyncResult *result, gpointer user_data)
{
    GAsyncResult **out = user_data;

    *out = g_object_ref (result);
}

static gboolean
run_change (const char *current, const char *new_secret, GError **error)
{
    GAsyncResult *result = NULL;
    gboolean ok;

    cc_atoll_password_change_async (current, new_secret, NULL, done_cb, &result);
    while (result == NULL)
        g_main_context_iteration (NULL, TRUE);
    ok = cc_atoll_password_change_finish (result, error);
    g_object_unref (result);
    return ok;
}

static void
test_pin_rule (void)
{
    g_assert_true (cc_atoll_password_is_pin ("1234"));
    g_assert_true (cc_atoll_password_is_pin ("123456789012"));
    g_assert_false (cc_atoll_password_is_pin ("123"));
    g_assert_false (cc_atoll_password_is_pin ("1234567890123"));
    g_assert_false (cc_atoll_password_is_pin ("12a4"));
    g_assert_false (cc_atoll_password_is_pin (""));
}

static void
test_success (void)
{
    g_autoptr(GError) error = NULL;
    g_autofree char *helper_in = NULL, *rekey_in = NULL, *calls = NULL;
    gsize len = 0;

    reset ("0");
    g_assert_true (run_change ("oldpw", "4711", &error));
    g_assert_no_error (error);

    helper_in = read_file ("helper.in", &len);
    g_assert_cmpmem (helper_in, len, "oldpw\0" "4711\0", 11);
    rekey_in = read_file ("rekey.in", &len);
    g_assert_cmpstr (rekey_in, ==, "4711\noldpw\n");
    calls = read_file ("calls", NULL);
    g_assert_cmpstr (calls, ==, "helper\nrekey\n");
}

static void
test_wrong_current (void)
{
    g_autoptr(GError) error = NULL;
    g_autofree char *calls = NULL;

    reset ("1");
    g_assert_false (run_change ("bad", "4711", &error));
    g_assert_error (error, CC_ATOLL_PASSWORD_ERROR, CC_ATOLL_PASSWORD_ERROR_WRONG_CURRENT);
    calls = read_file ("calls", NULL);
    g_assert_cmpstr (calls, ==, "helper\n");
    g_assert_null (read_file ("rekey.in", NULL));
}

static void
test_helper_failure (void)
{
    g_autoptr(GError) error = NULL;

    reset ("2");
    g_assert_false (run_change ("old", "4711", &error));
    g_assert_error (error, CC_ATOLL_PASSWORD_ERROR, CC_ATOLL_PASSWORD_ERROR_FAILED);
    g_assert_nonnull (strstr (error->message, "helper said no"));
    g_assert_null (read_file ("rekey.in", NULL));
}

static void
test_polkit_refused (void)
{
    g_autoptr(GError) error = NULL;

    reset ("126");
    g_assert_false (run_change ("old", "4711", &error));
    g_assert_error (error, CC_ATOLL_PASSWORD_ERROR, CC_ATOLL_PASSWORD_ERROR_NOT_ALLOWED);
    g_assert_null (read_file ("rekey.in", NULL));
}

static void
test_keyring_failure (void)
{
    g_autoptr(GError) error = NULL;
    g_autofree char *calls = NULL;

    reset ("0");
    g_setenv ("CC_ATOLL_KEYRING_REKEY", "/nonexistent-rekey", TRUE);
    g_test_expect_message (NULL, G_LOG_LEVEL_WARNING, "atoll-keyring-rekey: *");
    g_assert_false (run_change ("old", "4711", &error));
    g_assert_error (error, CC_ATOLL_PASSWORD_ERROR, CC_ATOLL_PASSWORD_ERROR_KEYRING);
    calls = read_file ("calls", NULL);
    g_assert_cmpstr (calls, ==, "helper\n");
    {
        g_autofree char *rekey = path_of ("rekey");
        g_setenv ("CC_ATOLL_KEYRING_REKEY", rekey, TRUE);
    }
}

static void
test_record_incomplete (void)
{
    g_autoptr(GError) error = NULL;
    g_autofree char *rekey_in = NULL, *calls = NULL;

    reset ("4");
    g_test_expect_message (NULL, G_LOG_LEVEL_WARNING, "atoll-set-own-password: *");
    g_assert_false (run_change ("old", "4711", &error));
    g_assert_error (error, CC_ATOLL_PASSWORD_ERROR, CC_ATOLL_PASSWORD_ERROR_RECORD);
    rekey_in = read_file ("rekey.in", NULL);
    g_assert_cmpstr (rekey_in, ==, "4711\nold\n");
    calls = read_file ("calls", NULL);
    g_assert_cmpstr (calls, ==, "helper\nrekey\n");
}

static void
test_record_incomplete_keyring_locked (void)
{
    g_autoptr(GError) error = NULL;

    reset ("4");
    g_setenv ("CC_TEST_REKEY_STATUS", "2", TRUE);
    g_test_expect_message (NULL, G_LOG_LEVEL_WARNING, "atoll-set-own-password: *");
    g_test_expect_message (NULL, G_LOG_LEVEL_WARNING, "atoll-keyring-rekey exited 2: *");
    g_assert_false (run_change ("old", "4711", &error));
    g_assert_error (error, CC_ATOLL_PASSWORD_ERROR, CC_ATOLL_PASSWORD_ERROR_KEYRING);
}

static void
test_available (void)
{
    g_setenv ("CC_ATOLL_SET_OWN_PASSWORD", "/nonexistent-helper", TRUE);
    g_assert_false (cc_atoll_password_available ());
    {
        g_autofree char *helper = path_of ("helper");
        g_setenv ("CC_ATOLL_SET_OWN_PASSWORD", helper, TRUE);
    }
    g_assert_true (cc_atoll_password_available ());
}

int
main (int argc, char *argv[])
{
    g_autofree char *helper = NULL, *rekey = NULL, *pkexec = NULL;
    int rc;

    g_test_init (&argc, &argv, NULL);
    dir = g_dir_make_tmp ("cc-atoll-password-XXXXXX", NULL);
    g_assert_nonnull (dir);

    write_script ("pkexec", "exec \"$@\"");
    write_script ("helper", "cat > \"$CC_TEST_DIR/helper.in\"\necho helper >> \"$CC_TEST_DIR/calls\"\n"
                            "[ \"$CC_TEST_HELPER_STATUS\" = 2 ] && echo 'helper said no' >&2\n"
                            "exit \"$CC_TEST_HELPER_STATUS\"");
    write_script ("rekey", "cat > \"$CC_TEST_DIR/rekey.in\"\necho rekey >> \"$CC_TEST_DIR/calls\"\n"
                           "exit \"${CC_TEST_REKEY_STATUS:-0}\"");
    pkexec = path_of ("pkexec");
    helper = path_of ("helper");
    rekey = path_of ("rekey");
    g_setenv ("CC_ATOLL_PKEXEC", pkexec, TRUE);
    g_setenv ("CC_ATOLL_SET_OWN_PASSWORD", helper, TRUE);
    g_setenv ("CC_ATOLL_KEYRING_REKEY", rekey, TRUE);

    g_test_add_func ("/atoll-password/pin-rule", test_pin_rule);
    g_test_add_func ("/atoll-password/success", test_success);
    g_test_add_func ("/atoll-password/wrong-current", test_wrong_current);
    g_test_add_func ("/atoll-password/helper-failure", test_helper_failure);
    g_test_add_func ("/atoll-password/polkit-refused", test_polkit_refused);
    g_test_add_func ("/atoll-password/keyring-failure", test_keyring_failure);
    g_test_add_func ("/atoll-password/record-incomplete", test_record_incomplete);
    g_test_add_func ("/atoll-password/record-incomplete-keyring-locked", test_record_incomplete_keyring_locked);
    g_test_add_func ("/atoll-password/available", test_available);

    rc = g_test_run ();
    return rc;
}
