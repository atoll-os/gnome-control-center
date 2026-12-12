# Atoll: cc-atoll-password.c needs GLib only, so the test builds it on its own
test_atoll_password = executable(
  'test-atoll-password',
  ['test-atoll-password.c', '../../../panels/system/users/cc-atoll-password.c'],
  include_directories: [top_inc, include_directories('../../../panels/system/users')],
  dependencies: [glib_dep, gio_dep],
)
test('test-atoll-password', test_atoll_password)
