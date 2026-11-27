project('machess', 'cpp', version: '0.1.0', default_options: ['cpp_std=c++17', 'warning_level=2'])
inc = include_directories('src')
core = static_library('machess-core', 'src/chess.cpp', include_directories: inc)
if get_option('tests')
  chess_test = executable('chess-test', 'tests/chess_test.cpp', link_with: core, include_directories: inc)
  test('legal chess rules and perft', chess_test, timeout: 120)
endif
glib = dependency('glib-2.0')
model = static_library('machess-model', 'src/model.cpp', include_directories: inc, dependencies: glib)
if get_option('tests')
  model_test = executable('model-test', 'tests/model_test.cpp', link_with: [model, core], include_directories: inc, dependencies: glib)
  test('config motion and clocks', model_test)
endif
