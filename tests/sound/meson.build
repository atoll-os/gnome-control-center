# The Sound panel on a PipeWire of the test's own; skipped where a program for it is missing
test_sound_panel = executable(
  'test-sound-panel',
  'test-sound-panel.c',
  include_directories: [top_inc, common_inc],
  dependencies: shell_deps + [libtestshell_dep, libgvc_dep, pulse_dep],
)

test(
  'test-sound-panel',
  find_program('test-sound-panel.sh'),
  args: [test_sound_panel, meson.current_source_dir()],
  timeout: 90,
)
