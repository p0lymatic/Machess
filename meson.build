project('machess', 'cpp', version: '0.1.0', default_options: ['cpp_std=c++17', 'warning_level=2'])
inc = include_directories('src')
core = static_library('machess-core', 'src/chess.cpp', include_directories: inc)
if get_option('tests')
  chess_test = executable('chess-test', 'tests/chess_test.cpp', link_with: core, include_directories: inc)
  test('legal chess rules and perft', chess_test, timeout: 120)
endif
