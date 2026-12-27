# The alerts of the mobile network; skipped where a program for it is missing
test_alerts_page = executable(
  'test-alerts-page',
  'test-alerts-page.c',
  include_directories: [top_inc, common_inc],
  dependencies: shell_deps + [libtestshell_dep],
)

foreach daemon: ['daemon', 'none']
  test(
    'test-alerts-page-' + daemon,
    find_program('test-alerts-page.sh'),
    args: [test_alerts_page, daemon],
    timeout: 60,
  )
endforeach
