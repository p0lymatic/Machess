project('machess', 'cpp', version: run_command('cat', 'VERSION', check: true).stdout().strip(), default_options: ['cpp_std=c++17', 'warning_level=2'])
inc = include_directories('src', '.')
version_config = configuration_data()
version_config.set_quoted('MACHESS_VERSION', meson.project_version())
package_arch = run_command('dpkg-architecture', '-qDEB_HOST_ARCH', check: true).stdout().strip()
cpp = meson.get_compiler('cpp')
if package_arch == 'amd64'
  if not cpp.compiles('#if !defined(__x86_64__) || __SIZEOF_POINTER__ != 8\n#error ABI mismatch\n#endif\nint main() {}', name: 'Debian amd64 ABI')
    error('Debian architecture disagrees with compiler ABI')
  endif
elif package_arch == 'armhf'
  if not cpp.compiles('#if !defined(__arm__) || !defined(__ARM_PCS_VFP)\n#error ABI mismatch\n#endif\nint main() {}', name: 'Debian ARM hard-float ABI')
    error('Debian architecture disagrees with compiler ABI')
  endif
endif
version_config.set_quoted('MACHESS_ARCH', package_arch)

core = static_library('machess-core', 'src/chess.cpp', include_directories: inc)
if get_option('tests')
  chess_test = executable('chess-test', 'tests/chess_test.cpp', link_with: core, include_directories: inc)
  test('legal chess rules and perft', chess_test, timeout: 120)
endif
glib = dependency('glib-2.0')
model = static_library('machess-model', ['src/model.cpp', 'src/input.cpp'], include_directories: inc, dependencies: glib)
if get_option('tests')
  model_test = executable('model-test', 'tests/model_test.cpp', link_with: [model, core], include_directories: inc, dependencies: glib)
  test('config motion and clocks', model_test)
endif
json = dependency('json-glib-1.0')
curl = dependency('libcurl')
session = static_library('machess-session', 'src/session.cpp', include_directories: inc, dependencies: [glib, json])
if get_option('tests')
  session_test = executable('session-test', 'tests/session_test.cpp', link_with: [session, core], include_directories: inc, dependencies: [glib, json])
  test('durable session history and recovery', session_test)
endif

protocol = static_library('machess-protocol', 'src/protocol.cpp', include_directories: inc, dependencies: [glib, json])
http = static_library('machess-http', 'src/http.cpp', include_directories: inc, dependencies: [glib, json, curl])
if get_option('tests')
  protocol_test = executable('protocol-test', 'tests/protocol_test.cpp', link_with: [protocol, model, core], include_directories: inc, dependencies: [glib, json])
  test('NDJSON and reconciliation', protocol_test)
  http_test = executable('http-test', 'tests/http_test.cpp', link_with: [http, protocol, model, core], include_directories: inc, dependencies: [glib, json, curl])
  test('curl multi HTTP fixtures', find_program('python3'), args: [files('scripts/http_fixture.py'), http_test], timeout: 20)
endif
client = static_library('machess-client', 'src/client.cpp', include_directories: inc, dependencies: [glib, json, curl])
if get_option('tests')
  client_test = executable('client-test', 'tests/client_test.cpp', link_with: [client, http, protocol, model, core], include_directories: inc, dependencies: [glib, json, curl])
  test('Board client lifecycle fixtures', find_program('python3'), args: [files('scripts/http_fixture.py'), client_test], timeout: 20)
endif

results = static_library('machess-result', 'src/result.cpp', include_directories: inc, dependencies: [glib, json])
if get_option('tests')
  result_test = executable('result-test', 'tests/result_test.cpp', link_with: [results, session, protocol, model, core], include_directories: inc, dependencies: [glib, json])
  test('result identity and server terminal gate', result_test)
endif

evaluation = static_library('machess-evaluation', 'src/evaluation.cpp', include_directories: inc)
if get_option('tests')
  evaluation_test = executable('evaluation-test', 'tests/evaluation_test.cpp', link_with: [evaluation, core], include_directories: inc)
  test('UCI scores mates and move quality', evaluation_test)
endif

engine = static_library('machess-engine', 'src/engine.cpp', include_directories: inc, dependencies: glib)
if get_option('tests')
  engine_test = executable('engine-test', 'tests/engine_test.cpp', link_with: [engine, evaluation, session, model, core], include_directories: inc, dependencies: [glib, json])
  test('UCI subprocess lifecycle fixtures', find_program('sh'), args: [files('scripts/uci-fixtures.sh'), meson.project_source_root() / 'tests/uci_fixture.py', engine_test], timeout: 30)
endif

review = static_library('machess-review', 'src/review.cpp', include_directories: inc, dependencies: glib)

offline = static_library('machess-offline', 'src/offline.cpp', include_directories: inc, dependencies: glib)
if get_option('tests')
  executable('review-stockfish', 'tests/review_stockfish.cpp', link_with: [review, engine, evaluation, session, model, core], include_directories: inc, dependencies: [glib, json])
  review_test = executable('review-test', 'tests/review_test.cpp', link_with: [review, offline, engine, evaluation, session, model, core], include_directories: inc, dependencies: [glib, json])
  test('post-game review lifecycle and fairness', find_program('sh'), args: [files('scripts/uci-fixtures.sh'), meson.project_source_root() / 'tests/uci_fixture.py', review_test], timeout: 25)
  offline_test = executable('offline-test', 'tests/offline_test.cpp', link_with: [offline, engine, evaluation, session, model, core], include_directories: inc, dependencies: [glib, json])
  test('offline persistence and online engine boundary', find_program('sh'), args: [files('scripts/uci-fixtures.sh'), meson.project_source_root() / 'tests/uci_fixture.py', offline_test], timeout: 20)
  stockfish_test = executable('stockfish-test', 'tests/stockfish_test.cpp', link_with: [offline, engine, evaluation, session, model, core], include_directories: inc, dependencies: [glib, json])
  crash_test = executable('crash-test', 'tests/crash_test.cpp', link_with: [offline, engine, evaluation, session, model, core], include_directories: inc, dependencies: [glib, json])
  test('SIGKILL durable continuation', find_program('python3'), args: [files('scripts/crash-fixtures.py'), crash_test, meson.project_source_root() / 'tests/uci_fixture.py'], timeout: 25)
  # Mandatory explicit smoke command: system engine is an optional package dependency.

endif
gtk = dependency('gtk+-2.0')
cairo = dependency('cairo')
rsvg = dependency('librsvg-2.0')
hildon = dependency('hildon-1', required: get_option('hildon'))
version_config.set_quoted('MACHESS_PLATFORM', hildon.found() ? 'leste' : 'desktop')
configure_file(output: 'version.hpp', configuration: version_config)
ui_args = ['-DMACHESS_DATA_DIR="' + get_option('prefix') / get_option('datadir') / 'machess' + '"', '-DMACHESS_SOURCE_DATA_DIR="' + meson.project_source_root() / 'data' + '"']
if hildon.found()
  ui_args += '-DHAVE_HILDON=1'
endif
threads = dependency('threads')
gio = dependency('gio-2.0')
updater = static_library('machess-updater', 'src/updater.cpp', include_directories: inc, dependencies: [glib, gio, json, curl, threads])
if get_option('tests')
  executable('updater-probe', 'tests/updater_probe.cpp', link_with: updater, include_directories: inc, dependencies: [glib, gio, json, curl, threads])
  updater_test = executable('updater-test', 'tests/updater_test.cpp', link_with: updater, include_directories: inc, dependencies: [glib, gio, json, curl, threads])
  test('updater HTTP and security fixtures', find_program('python3'), args: [files('tests/updates_fixture.py'), updater_test], timeout: 60)
endif
engine_store = static_library('machess-engine-store', 'src/engine_store.cpp', include_directories: inc, dependencies: [glib, json, curl, threads])
if get_option('tests')
  engine_store_test = executable('engine-store-test', 'tests/engine_store_test.cpp', link_with: engine_store, include_directories: inc, dependencies: [glib, json, curl, threads])
  test('engine store manifest/download/security fixtures', find_program('python3'), args: [files('tests/engines_fixture.py'), engine_store_test], timeout: 60)
endif

machess = executable('machess', ['src/main.cpp', 'src/ui.cpp', 'src/ui_review.cpp', 'src/ui_motion.cpp', 'src/ui_input.cpp', 'src/ui_burst_smoke.cpp', 'src/ui_updates.cpp'],
  include_directories: inc, link_with: [updater, engine_store, review, results, offline, engine, evaluation, session, client, http, protocol, model, core],
  dependencies: [gtk, cairo, rsvg, glib, gio, json, curl, threads, hildon], cpp_args: ui_args, install: true)
install_subdir('data/pieces', install_dir: get_option('datadir') / 'machess')
install_data('LICENSE', 'THIRD_PARTY.md', install_dir: get_option('datadir') / 'doc/machess')
install_data('data/machess.desktop', install_dir: get_option('datadir') / 'applications')
if hildon.found()
  # Hildon's menu XML reads only /usr/share/applications/hildon.
  install_data('data/machess.desktop', install_dir: get_option('datadir') / 'applications/hildon')
endif
install_data('data/machess.svg', install_dir: get_option('datadir') / 'icons/hicolor/scalable/apps')
# hildon-desktop looks launcher icons up with GTK_ICON_LOOKUP_NO_SVG, so ship PNGs.
install_data('data/machess-48.png', rename: 'machess.png', install_dir: get_option('datadir') / 'icons/hicolor/48x48/apps')
install_data('data/machess-64.png', rename: 'machess.png', install_dir: get_option('datadir') / 'icons/hicolor/64x64/apps')
if get_option('tests')
  executable('online-probe', 'tests/online_probe.cpp', link_with: [http, protocol, model, core], include_directories: inc, dependencies: [glib, json, curl])
endif

if get_option('tests')
  test('release contract', find_program('python3'), args: files('tests/release_contract_test.py'))
endif

