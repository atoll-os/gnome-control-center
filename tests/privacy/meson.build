# The Screen Lock page with a hostnamed and an AccountsService of python-dbusmock; skipped where a program for it is missing
test_screen_page = executable(
  'test-screen-page',
  'test-screen-page.c',
  include_directories: [top_inc, common_inc],
  dependencies: shell_deps + [accounts_dep, libtestshell_dep],
)

foreach chassis: ['handset', 'laptop']
  test(
    'test-screen-page-' + chassis,
    find_program('test-screen-page.sh'),
    args: [test_screen_page, chassis],
    timeout: 60,
  )
endforeach
