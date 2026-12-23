# The connection editor on a NetworkManager of python-dbusmock; skipped where a program for it is missing
test_connection_editor = executable(
  'test-connection-editor',
  'test-connection-editor.c',
  include_directories: [top_inc, common_inc],
  dependencies: shell_deps + [libtestshell_dep, dependency('libnm')],
)

test(
  'test-connection-editor',
  find_program('test-connection-editor.sh'),
  args: [test_connection_editor],
  timeout: 60,
)
