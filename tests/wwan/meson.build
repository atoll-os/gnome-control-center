# The Mobile Network panel's dialogs on a ModemManager of python-dbusmock; skipped where a program for it is missing
test_wwan_dialogs = executable(
  'test-wwan-dialogs',
  'test-wwan-dialogs.c',
  include_directories: [top_inc, common_inc],
  dependencies: shell_deps + network_manager_deps + [libtestshell_dep],
)

test(
  'test-wwan-dialogs',
  find_program('test-wwan-dialogs.sh'),
  args: [test_wwan_dialogs],
  timeout: 60,
)
