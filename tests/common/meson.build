test_shell_model = executable(
  'test-shell-model',
  'test-shell-model.c',
  include_directories: [top_inc, common_inc],
  dependencies: common_deps + [libshell_dep, libwidgets_dep],
)

test('test-shell-model', test_shell_model)

test_units = [
  'test-hostname',
  # 'test-time-entry', # FIXME
]

cflags = [
  '-DTEST_SRCDIR="@0@"'.format(meson.current_source_dir()),
  '-DTEST_TOPSRCDIR="@0@"'.format(meson.project_source_root())
]

foreach unit: test_units
  exe = executable(
                  unit,
           unit + '.c',
    include_directories : [ top_inc, common_inc ],
           dependencies : common_deps + [libwidgets_dep],
                 c_args : cflags,
  )
  test(unit, exe)
endforeach

# Rows in a phone's width; the display is Xvfb's, so it runs only where xvfb-run and its xauth are
xvfb_run = find_program('xvfb-run', required: false)
if xvfb_run.found() and find_program('xauth', required: false).found()
  test_narrow_rows = executable(
    'test-narrow-rows',
    'test-narrow-rows.c',
    include_directories: [top_inc, common_inc],
    dependencies: shell_deps + [libtestshell_dep],
    c_args: cflags,
  )
  test(
    'test-narrow-rows',
    xvfb_run,
    args: ['-a', test_narrow_rows],
    env: ['GDK_BACKEND=x11', 'GSK_RENDERER=cairo', 'GTK_A11Y=none', 'LC_ALL=C.UTF-8', 'GSETTINGS_BACKEND=memory'],
    timeout: 60,
  )

  test_sheet_titles = executable(
    'test-sheet-titles',
    'test-sheet-titles.c',
    include_directories: [top_inc, common_inc],
    dependencies: shell_deps + network_manager_deps + [accounts_dep, libtestshell_dep],
  )
  test(
    'test-sheet-titles',
    find_program('dbus-run-session'),
    args: ['--', xvfb_run, '-a', test_sheet_titles],
    env: ['GDK_BACKEND=x11', 'GSK_RENDERER=cairo', 'GTK_A11Y=none', 'LC_ALL=C.UTF-8', 'GSETTINGS_BACKEND=memory'],
    timeout: 60,
  )

  test_window_narrow = executable(
    'test-window-narrow',
    'test-window-narrow.c',
    include_directories: [top_inc, common_inc],
    dependencies: shell_deps + [libtestshell_dep],
    c_args: cflags,
  )
  test(
    'test-window-narrow',
    find_program('dbus-run-session'),
    args: ['--', xvfb_run, '-a', test_window_narrow],
    env: ['GDK_BACKEND=x11', 'GSK_RENDERER=cairo', 'GTK_A11Y=test', 'LC_ALL=C.UTF-8', 'GSETTINGS_BACKEND=memory'],
    timeout: 60,
  )

  test_dialogs_narrow = executable(
    'test-dialogs-narrow',
    ['test-dialogs-narrow.c', global_shortcuts_dialog_sources],
    include_directories: [top_inc, common_inc],
    dependencies: shell_deps + [keyboard_panel_dep, dependency('libgxdp'), libtestshell_dep],
    c_args: cflags,
    # a printer without a server
    link_args: [
      '-Wl,--wrap=get_ipp_attributes_async',
      '-Wl,--wrap=get_named_dest_async',
      '-Wl,--wrap=printer_get_ppd_async',
    ],
  )
  test(
    'test-dialogs-narrow',
    find_program('dbus-run-session'),
    args: ['--', xvfb_run, '-a', test_dialogs_narrow],
    env: ['GDK_BACKEND=x11', 'GSK_RENDERER=cairo', 'GTK_A11Y=none', 'LC_ALL=C.UTF-8', 'GSETTINGS_BACKEND=memory'],
    timeout: 180,
  )
endif
