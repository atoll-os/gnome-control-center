# The Displays panel's settings with a Mutter of python-dbusmock; skipped where a program for it is missing
test_rotation_button = executable(
  'test-rotation-button',
  'test-rotation-button.c',
  include_directories: [top_inc, common_inc],
  dependencies: shell_deps + [libtestshell_dep],
)

foreach schema: ['with-key', 'without-key']
  test(
    'test-rotation-button-' + schema,
    find_program('test-rotation-button.sh'),
    args: [test_rotation_button, schema],
    timeout: 60,
  )
endforeach
