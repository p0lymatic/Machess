# Реализация и проверка

Начальная точка: GitHub main `95424f2`, исходный MIT LICENSE сохранён.
Дизайн: просмотрены game.png, appearance.png, styles.png, index.html,
assets.js и theme.js. Доска 400px в центре 800×480; без нарисованной
системной панели. Классические пути Burnett, две авторские альтернативы,
кривая 1−(1−t)^4 и синусоидальный подъём из утверждённого прототипа.

План проверяемых этапов: шахматные правила; конфигурация/анимация;
протокол/транспорт; нативный интерфейс; интеграция/упаковка/снимки.
Сборка хоста не используется: Debian container, 2 CPU, 2 GiB, Ninja -j2.
Публикация и push не выполняются.

## Шахматные правила (первый этап)

Собственное ядро MIT, без движка. Первый запуск tests/chess_test.cpp
завершился ошибкой отсутствующего chess.hpp (artifacts/chess-red.log).
Затем g++ -std=c++17 -O2: exit 0. Исполнены perft начальной позиции
до глубины 4 (197281) и Kiwipete до глубины 3 (97862), рокировка через шах,
взятие на проходе с раскрытием короля, превращение в коня, мат, пат,
повторение, правило 50 ходов, недостаточный материал, FEN и SAN.

## Настройки и движение

tests/model_test.cpp сначала не собирался без model.hpp (model-red.log),
затем прошёл в контейнере: конфигурация проверяет цвета/перечисления/длительность,
сохраняется атомарно с mode 0600. Проверены концы кривой, нелинейная середина,
прерывание и off, монотонные часы и ограниченный backoff. Meson test exit 0.

## Протокол и транспорт

Фокусный тест сначала выявил приём gameFull чужой партии (protocol-red.log);
исправлен отказ от чужого ID. Затем protocol-test exit 0: фрагменты/пустые строки
NDJSON, лимит строки 1MiB, некорректный хвост, атомарный replay легальных ходов,
дубликаты/устаревшие состояния, жизненный цикл событий, encoding, файл токена.
http-test сначала не собирался без http.hpp; затем реальный curl multi против
localhost HTTP fixture: POST encoding, фрагментированный поток, отмена один раз,
HTTP 429 и Retry-After 65. Полный тест Meson exit 0.

## Человеческий Board API

client-test: сначала отсутствовал client.hpp; после реализации прошёл интеграционный
сценарий localhost: account → events/playing → gameFull → отправка e2e4 без
оптимистического изменения доски → gameState → обрыв → reconnect/gameFull с e7e5;
проверены блокировка второго/чужого хода, отказ HTTP 400 без изменения позиции,
создание/отмена вызова, logout без возобновления запросов. Это офлайн-фикстуры,
не аутентифицированная партия Lichess. Пять наборов Meson: 5 OK, 0 failed.
Официальная спецификация прочитана с https://lichess.org/api и
https://github.com/lichess-org/api/tree/master/doc/specs .

## Нативный GTK2 интерфейс

Smoke сначала завершился отсутствием бинарника (ui-red.log), после реализации
нашёл повторный gtk_main_quit при разрушении окна; обработчик исправлен.
Повторный scripts/smoke.sh с G_DEBUG=fatal-criticals: exit 0.
Запускается настоящий GTK2 под Xvfb, не HTML. События GdkEventButton проходят
обработчик двух кликов: 6 легальных ходов испанской партии, выбор/снятие выбора,
отказ b5b4, flip, нативный выбор превращения в коня, прерывание двух анимаций,
три набора SVG (36 растровых кэшированных поверхностей), три доски, resize,
окна оформления и входа. Скриншоты artifacts/native-*.png.

Визуальное сравнение с design/reference-v3/game.png: нативный снимок 800×480,
доска x=200, y=59, 400×400 (эталон y=62); игроки слева, ходы справа. Вместо
прототипной системной панели — компактный GTK-заголовок с нативной кнопкой.
Локальный экран честно показывает «Без часов», без вымышленных рейтингов.
GTK-контролы на desktop используют установленную системную тему (светлую);
это проверка GTK fallback, не Hildon и не испытание устройства Leste.

## Упаковка и живой запрос без авторизации

scripts/build.sh: сборка Meson/Ninja -j2, 5 тестовых наборов OK, exit 0.
build/online-probe: настоящий TLS GET https://lichess.org/api/account без токена,
HTTP 401, exit 0. Проверка сертификата включена, редиректы отключены, User-Agent
Machess задан. Никакой аутентифицированной сетевой партии этим не проверено.
scripts/package.sh: exit 0; artifacts/machess_0.1.0_amd64.deb (~1.1MiB),
архитектура хоста, не поддельный ARM-пакет. Пакет установлен dpkg в отдельном
bounded-контейнере, куда смонтирован только artifacts, исходников нет.
/usr/bin/machess --smoke-test: exit 0, 36 assets, весь GTK smoke OK;
artifacts/installed-native-game.png и installed-smoke.log.

Debian scaffolding с обязательным -Dhildon=enabled находится в debian/.
Реальные имена libhildon1-dev/libhildon1 сверены с официальным
https://github.com/maemo-leste/hildon/blob/master/debian/control .
Эта целевая Hildon/ARM сборка и debuild здесь не выполнялись.

## Дополнительная проверка надёжности

Новые тесты сначала воспроизвели два дефекта: moves:null принимался как пустая
партия (hardening-red.log), лимит HTTP относился только к одной порции чтения
(http-limit-red.log). Исправлено: строгий строковый moves, проверка ID даже до
первой загрузки, лимит всего ответа 4MiB, инкрементальное применение gameState,
полный replay при reconnect, finish NDJSON при закрытии успешного потока.
Для heartbeat используется 30-секундный предел молчания, а не скорость 1 байт/с,
которая ошибочно прерывала бы нормальные пустые строки Lichess раз в 7 секунд.
Сетевые ошибки видны на игровом экране и полностью в tooltip.
Окна меню/профиля/оформления плавно проявляются только при наличии compositor;
без compositor и в режиме off используются обычные нативные появления.
Composited-переходы в Xvfb не проверены.
reliability.log: 5 наборов OK, 0 failed; GTK smoke exit 0.

## Финальные команды и свидетельства (28.11.2026)

```sh
scripts/container.sh scripts/build.sh
scripts/container.sh scripts/smoke.sh
scripts/container.sh scripts/package.sh
scripts/verify-installed.sh
# Не входит в обычные офлайн-тесты; один живой запрос без токена:
scripts/container.sh build/online-probe
```

Финальная сборка и проверки: `artifacts/release-check.log`, exit 0,
5/5 Meson suites OK, 0 failed. GTK smoke exit 0, в том числе настоящий клик
кнопки меню, переход к оформлению, сигналы списков, сохранение и загрузка
изменений, окно игрока. Клиентские HTTP-фикстуры проверяют draw/yes и resign,
завершение партии серверным событием, остановку часов и запрет дальнейшего хода.
Форматирование C++ приведено к .clang-format; проектные предупреждения
misleading-indentation устранены. Остаются deprecation warnings заголовков
GTK2 и совместимого с Leste вызова librsvg.

| Артефакт | Содержимое |
| --- | --- |
| `build/machess` | Выполненный desktop GTK2 бинарник |
| `artifacts/machess_0.1.0_amd64.deb` | Собранный и установленный desktop пакет |
| `artifacts/native-game.png` | Нативное окно 800×480, доска 400×400 |
| `artifacts/native-motion.png` | Кадр движения реальной Cairo-доски |
| `artifacts/native-selection.png`, `native-flipped.png` | Выбор и переворот |
| `artifacts/native-wood.png`, `native-tournament.png` | Другие фигуры и поверхности |
| `artifacts/native-appearance.png`, `native-menu.png`, `native-profile.png` | Нативные диалоги |
| `artifacts/native-login.png`, `native-resized.png` | Вход без токена, размер 680×420 |
| `artifacts/installed-native-game.png` | Запуск из установленного .deb без исходников |
| `artifacts/installed-smoke.log` | dpkg install + весь GTK smoke, exit 0 |
| `artifacts/package.log` | Сборка, пять тестов и живой HTTP 401 без токена |

Сборочные продукты, снимки, логи и зависимости не включены в Git.
LICENSE побайтно совпадает с исходным коммитом. Remote history/config сохранены.
Push, создание репозиториев, а также изменения хостовых пакетов/сервисов/
аутентификации не выполнялись. Установленные build dependencies находятся
только в Docker image; процесс ограничен 2 CPU, 2GiB, без дополнительного swap.

## Непроверенные области и ограничения MVP

- На настоящем Maemo Leste/Hildon/ARM не собиралось и не запускалось.
  `hildon=auto` использует Hildon, когда он установлен; `-Dhildon=enabled`
  требует его при сборке. Нативные HildonProgram/Window/AppMenu предусмотрены.
  Путь debhelper в `debian/` и cross/target build не выдаются за проверенные.
- Авторизованная игра, настоящие вызовы, ничья/сдача, reconnect и часы на
  Lichess с пользовательским аккаунтом не упражнялись: токен не предоставлялся.
  Их выполненные проверки используют явно обозначенный localhost HTTP fixture.
  Единственный живой online flow: TLS GET /api/account → HTTP 401 без токена.
- OAuth PKCE отсутствует. Реализован разрешённый альтернативный вход через
  принадлежащий пользователю обычный файл без symlink и с закрытыми правами.
  Токен хранится в памяти сессии, не записывается конфигурацией и не журналируется.
- Создание вызова: обычные шахматы, 15+10, без рейтинга. Входящие рапид и
  классические обычные вызовы принимаются из списка. Сайтовые пулы и варианты
  Chess960 не реализованы. Локальная игра — без часов, что явно указано в UI.
- Compositor-only fade окон предусмотрен, но Xvfb не проверяет compositing,
  тактильные ощущения, производительность и системную тему реального устройства.
- CI не запускался. Публикацию двух remotes выполняет родитель после review.

## Последовательность завершённых коммитов

1. `798c2f0` — baseline: утверждённый дизайн, инструкции, изолированная сборка.
2. `bc95b19` — легальные шахматы, perft и специальные правила.
3. `951195a` — проверяемые настройки, анимация, монотонные часы.
4. `358339d` — NDJSON, согласование событий, curl multi и отмена.
5. `5d3f5e0` — Board account/games/moves/challenges, reconnect.
6. `ced2935` — GTK2 UI, оформление, кэш SVG, нативный smoke.
7. `ebfbffd` — desktop/deb, установленный UI и живой TLS 401.
8. `3ad5243` — строгий JSON, полный предел ответа, heartbeat/reconnect.
9. `dc1054f` — читаемый C++, проверки меню/настроек/терминальных действий.
10. Финальный documentation/build-handoff commit — README, воспроизводимая
    проверка установленного пакета, сериализация bootstrap, этот отчёт.

## Следующий этап: офлайн-соперник и продолжение

TASK_OFFLINE.md: отдельный асинхронный UCI-процесс, восемь уровней Stockfish,
журнал начального FEN и всех UCI-ходов с атомарной записью до принятия хода,
восстановление цвета/режима и строгая граница с человеческим Board API.
Проверка по вертикальным RED→GREEN этапам; затем настоящий Stockfish, GTK
close/relaunch, пакет и установленный desktop fallback. Maia — только при
наличии подлинного lc0 и совместимых локальных весов, без подмены Stockfish.

### Журнал сеанса

`tests/session_test.cpp`: RED — отсутствующий session.hpp
(`artifacts/offline-session-red.log`); GREEN — все 6 suites, exit 0
(`offline-session-green.log`). Частный каталог/файл, запрет symlink и чужих
владельцев, lock от одновременного открытия, ограниченная схема v1,
полный легальный replay, write/EINTR/fsync/rename/fsync каталога.
Повреждённый сеанс не перезаписывается; явная замена архивирует его.

### Асинхронный UCI

RED: отсутствующий engine.hpp (`offline-engine-red.log`). GREEN: 7 suites,
exit 0 (`offline-engine-green.log`). Отдельный argv-процесс, неблокирующие
socket/pipe, ограниченные очереди/строки и чтение stderr, deadlines, проверка
легальности bestmove, stop/quit/TERM/KILL/reap без ожидания в GTK tick.
Фикстуры проверили chunked stdout, диапазоны Skill Level, отсутствующий движок,
неподдерживаемые параметры, crash, timeout, flood, stderr, отмену и generation.
Изолированный machess-build:bookworm дополнен только Debian Stockfish 15.1-4
через scripts/ensure-stockfish-image.sh (2CPU/2GiB). Хост не изменялся.

### Владение офлайн-партией и граница online

RED: отсутствующий offline.hpp (`offline-controller-red.log`); GREEN: 8 suites,
exit 0 (`offline-controller-green.log`). Offline — единственный владелец истины:
сначала durable save, затем доска/история и уведомление UI. Сторона игрока,
первый ход компьютера, восстановление хода бота, терминальные состояния,
сохранность партии при отсутствующем движке и отказе записи проверены на
реальных дочерних UCI-фикстурах. Переход в online синхронно инвалидирует
поколение и закрывает вход/выход движка; stale ответ не меняет доску и не
может попасть в Board API. Явная замена сохраняет независимую приватную
архивную копию до атомарной подмены основного файла.

### Устойчивость к аварии и строгая схема

Дополнительные RED: отсутствующие явные лимиты в записи
(`offline-durability-red.log`) и принятие дублированного ключа JSON
(`offline-schema-red.log`). Исправлены; сохранение v1 содержит фактические
movetime/depth/nodes и отвергает неизвестные/дублированные поля, неверные типы,
невозможные права рокировки/en passant, нелегальную историю и усечённые файлы.
Тест короткой записи через RLIMIT_FSIZE оставляет предыдущий сеанс целым.

`offline-regression.log`: 9 suites, exit 0. Новая SIGKILL-фикстура убивает
внешним процессом владельца реальной модели сеанса после локального хода,
во время UCI-поиска, после ответа бота и в завершённой партии. Новый процесс
восстанавливает историю/цвет и делает ровно один свежий ход, когда нужно.
PR_SET_PDEATHSIG завершает движок и при аварийной гибели родителя.
Maia1 проверен только протокольной фикстурой: локальный путь весов, CPU blas,
go nodes 1 и отказ при отсутствии весов. Это не проверка настоящей Maia.

### Нативный офлайн UI и реальный движок

`src/ui.cpp`: нативный диалог «С компьютером», цвет и восемь уровней;
необязательные выбор executable/весов и профиль Maia1 вынесены в раскрываемый
раздел. Все ответы используют прежний путь Animation и кеш 36 SVG. На обычном
старте сеанс восстанавливается сразу; интерфейс не выдаёт online resume за
локальную партию. Вход в Lichess приостанавливает UCI; открытие online-партии
сначала durable-сохраняет ID/owner и инвалидирует процесс движка.

`scripts/offline-verify.sh`: выполнен с --network=none, 2 CPU/2 GiB,
Ninja -j2; exit 0. `artifacts/offline-final-build.log`: 9 suites PASS,
включая исходные 5. `offline-stockfish.log`: настоящий Stockfish 15.1,
16 сценариев (уровни 1–8 × human white/black), несколько легальных ответов
и restore после человеческого хода; exit 0. Измеренный ru_maxrss дочернего
процесса 136160–136180 KiB в повторных запусках (~133 MiB), включая NNUE. Это desktop
amd64, не обещание расхода или скорости на ARM/N900; Hash=16 MiB — лишь кеш.

`offline-baseline.log`: прежний нативный GTK smoke PASS, снимки вынесены в
`artifacts/offline-baseline/`, исходные baseline-артефакты не заменены.
`offline-native.log`: отдельные реальные GTK-процессы setup/close/relaunch,
ход человека и ответ Stockfish, восстановление с ходом бота, игра чёрными,
переход online без engine submit — PASS. Дополнительно процесс GTK получает
SIGKILL прямо во время реального поиска (ожидаемый exit 137), новый процесс
восстанавливает сохранённый человеческий ход и получает один свежий ответ.
Общий script exit 0. Снимки и копии состояний:
`artifacts/offline-native/{setup,resume,thinking,resume-thinking,crash-thinking,resume-crash,black,resume-black,online}/`.

Визуально проверены native-bot.png/config.png при 800×480: доска остаётся
400px с x=200; слева реальные стороны/Stockfish, справа SAN/уровень, нативный
компактный GTK header без фальшивой системной панели. Цвет chrome определяется
системной темой; на Xvfb это desktop GTK2 fallback.

### Последняя проверка восстановления после ошибок

`offline-replace-red.log` → `offline-replace-green.log`: терминальная партия
не принимает повторную сдачу; неудачная новая партия не оставляет прежнюю
локальную партию заблокированной. После восстановления записи можно продолжить
тот же ход. Предыдущая версия сеанса сохраняется при отказе архивирования.


### Пакет и окончательная проверка

Команды выполнены, exit 0:

```sh
scripts/offline-verify.sh
scripts/container.sh env MACHESS_PACKAGE_OUTPUT=artifacts/offline-package scripts/package.sh
MACHESS_PACKAGE=artifacts/offline-package/machess_0.1.0_amd64.deb scripts/verify-installed.sh
```

Новый пакет: `artifacts/offline-package/machess_0.1.0_amd64.deb`,
SHA256 `c2a61b19160d9906743cbe475a12d1c2d5214090b2e76b1b06ab53d93061ce73`.
`offline-package.log`: 9 suites PASS, упаковка amd64 PASS; `offline-package-contents.log`:
Suggests stockfish, только приложение/данные/лицензии, движок не вложен.
`offline-installed.log`: dpkg -i и исходный native smoke, все девять стадий
бот/восстановление/SIGKILL/online boundary — PASS. Контейнеру установленного
пакета не монтировались исходники; сеть отключена, лимиты 2 CPU/2 GiB.
Снимки установленного приложения: `artifacts/offline-installed/offline/`.

Проверка online в новом smoke — только локальная граница с фиктивным ID,
без авторизации и сети. Авторизованная Board API партия не исполнялась;
ранее проверенный unauthenticated TLS flow остаётся описан выше. Реальные
ARM/Hildon/N900 сборка, ресурсы и быстродействие не проверены.

Maia: `artifacts/offline-maia-availability.log` — apt-cache show lc0 в
изолированном Debian Bookworm после обновления индексов: «No packages found»
(exit 100). Поэтому lc0 не собирался из исходников, веса не скачивались.
Реальный Maia1 не запускался; доступен только совместимый необязательный
профиль (CPU blas, локальные подлинные веса, go nodes 1), покрытый UCI-фикстурой.
Нет подмены Stockfish или заявлений о Maia2/3.

При первом запуске упаковки переменная MACHESS_PACKAGE_OUTPUT была ошибочно
передана обёртке снаружи Docker и не попала в контейнер: прежний .deb по пути
`artifacts/machess_0.1.0_amd64.deb` был заменён. Новый .deb затем собран по
отдельному пути выше. Baseline-пакет пересобран из неизменённого `cf80950`
в `.cache/offline-baseline-source/` и возвращён на прежний путь; это повторная
сборка, не утверждение побайтовой идентичности исходному артефакту.
Лог: `artifacts/offline-baseline-package-recreated.log`, exit 0. Остальные
исходные baseline screenshot/log evidence, LICENSE, reference-v3 и фигуры
сохранены. Для параметров внутри Docker используйте `scripts/container.sh env …`.

CODEX_RESULT.md не редактировался этой задачей. Финальный handoff вынесен
в игнорируемый CODEX_OFFLINE_RESULT.md. Push не выполнялся.
