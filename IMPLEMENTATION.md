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

Офлайн-режим: отдельный асинхронный UCI-процесс, восемь уровней Stockfish,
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

## Результаты и реальный послематчевый разбор

Утверждённые PNG, HTML, исходные SVG-пути
и motion снова просмотрены; `data/machess.svg` (мандарин), LICENSE и baseline
не менялись. Результат — отдельный GTK2 dialog с нативными кнопками; обычная
доска и экран разбора сохраняют 400×400 по центру при 800×480. Системная панель
не рисуется. Векторные #, звезда, галочка, ?!, ?, ??, стрелка и знак равенства
нарисованы Cairo, без emoji и заимствованных proprietary assets.

Результат различает локальных белых/чёрных и сторону пользователя против бота;
пат всегда даёт ½–½. При сдаче боту проигрывает сторона человека, независимо
от очереди хода. Online-победитель берётся из подтверждённого серверного
`winner`, а не вычисляется по доске. Для неизвестного конечного результата
`unknownFinish` без победителя показано `*`, без выдуманной ничьей.
`started`, `created`, неизвестный статус, неподгруженная игра, отключение или
один сохранённый online ID не разрешают разбор. Основание статусов —
[официальная схема Lichess](https://github.com/lichess-org/api/blob/master/doc/specs/schemas/GameStatusName.yaml).

Окно открывается один раз при переходе к результату. После закрытия серверные
обновления не открывают его вновь. При запуске с завершённым сохранением
показана конечная доска; результат и разбор доступны из меню, без обязательного
повторного модального окна. Сеанс v2 читает v1; после подтверждённого online
завершения атомарно сохраняет полную историю, серверный статус и победителя,
привязывая снимок к прежнему ID/владельцу. Живой online-сеанс по-прежнему
сохраняет только данные переподключения. Навигация разбора не вызывает save.

Разбор выполняет отдельный асинхронный UCI-процесс Stockfish (системного или скачанного через приложение).
Сложность соперника и выбранный Maia-профиль на него не влияют. Используются
максимальный Skill Level из ответа движка, Threads 1, Hash 16 MiB, Ponder false,
UCI_LimitStrength false и MultiPV 1 при наличии соответствующих опций.
Бюджет каждой позиции: `go movetime 350 depth 16 nodes 150000`; первый
достигнутый предел завершает поиск. Проверен настоящий **Stockfish 15.1**,
не fixture в роли игрового анализатора. Протокол сверялся с
[исходниками Stockfish 15.1](https://github.com/official-stockfish/Stockfish/blob/sf_15.1/src/uci.cpp).
Процесс опрашивается главным GTK-циклом, без синхронного ожидания поиска.

`info` принимается только с depth > 0, точным cp/mate, основной PV и легальной
линией; multipv > 1, lowerbound/upperbound, неполные и некорректные числа
отбрасываются. Точные строки сохраняются по первому ходу PV: финальный
`bestmove` может выбрать кандидата предыдущей завершённой итерации, и получает
соответствующую ему оценку. Оценка всегда со стороны белых; мат хранит знак и
расстояние отдельно от cp, включая знак точного #0. Мат, пат и автоматическая
ничья получают точную оценку ядра, без поиска несуществующего хода.

Категории приблизительные и зависят от короткого поиска. Для cp используется
авторская функция `E(cp) = 1 / (1 + exp(-cp / 300))`; для матовой оценки E = 1
у победителя и 0 у проигрывающего. Для каждого хода берётся положительная
потеря E со стороны сделавшего ход игрока между оценкой до и после хода:

- ≥ 0.30 — «Зевок», ≥ 0.15 — «Ошибка», ≥ 0.07 — «Неточность»;
- иначе «Хороший»; «Лучший» требует совпадения с основной PV и потери < 0.02;
- упущенный найденный выигрыш форсированным матом — минимум «Неточность»,
  даже если cp остаётся очень большим; переворот выигрышного мата в проигрышный
  — «Зевок»;
- единственный легальный ход — «Вынужденный»; фактический мат — «Мат».

E здесь — лишь шкала сравнения, не калиброванная вероятность победы. Уже
проигранная или выигранная позиция может получить «Хороший» при большой потере
материала, если итоговая E почти не изменилась. Нет утверждений о «блестящих»
жертвах или копировании чужого алгоритма. Точность Machess добавлена позже;
её формула и ограничения описаны в разделе Review UX ниже.

Исходный экран показывал выбранный ply, доску после хода, оценку белых, глубину и
лучшую линию из позиции до хода. В Review UX левую колонку занимает точность. Появляются только вычисленные оценки/значки;
ожидание, частичный результат и ошибки различимы. Начало/Назад/Вперёд/Конец,
клавиатура и клики по списку меняют отдельную доску просмотра. Колесо
прокручивает длинную запись. Закрытие, смена игры и live-online отменяют поиск
и завершают/reap процесс; поколение ответа не позволяет применить старую
оценку. Таймаут/сбой сохраняет честные частичные результаты, «Повторить»
продолжает отсутствующие позиции. Если системного Stockfish нет, сохранение
остаётся доступным; после установки системного движка можно повторить разбор.
Кеш только в памяти: версия review-v1, SHA-256 начального FEN/всей истории/
режима/online ID/владельца/результата/пути и stat движка/бюджета плюс фактический
UCI identity. Файлы анализа не импортируются и не пишутся поверх сеанса.

Тесты `result_test`, `evaluation_test`, `review_test` добавлены до реализации
соответствующих интерфейсов и сначала не собирались из-за отсутствующих
заголовков. Дополнительно сохранены реальные красные прогоны
`artifacts/results-review/fallback-before.log` (несовпадение финального bestmove)
и `ui-before.log` (ещё не реализованный native review scenario). Регрессии
проверяют идентичность результата, серверный мат при статусе started,
сохранение v1/v2, cp/mate/границы/знаки обоих цветов/#0, категории, partial
resume, неверный/отсутствующий/упавший движок, таймаут, сохранение частичных
оценок после сбоя, смену поколения/игры и запрет обоих движков в live online.
Результаты итоговых прогонов и упаковки приведены ниже.

Итоговый запуск `scripts/results-review-verify.sh` — **exit 0**, контейнер
`--network=none --cpus=2 --memory=2g --memory-swap=2g`, Ninja -j2:

- `scripts/build.sh`: **12/12 Meson suites**, 0 failures/timeouts;
  `artifacts/results-review/build-tests.log`.
- `build/review-stockfish` на закрытой временной копии исходного сеанса:
  **exit 0**. Позиция Qg7# найдена как мат; Qh7+ вместо Qg7# теряет ферзя
  до ничьей и классифицирована как зевок. Проверены мат чёрных, его отрицательный
  знак и полный настоящий 39-ply `20.Qd7#`; 40 позиций разобраны реальным
  Stockfish, последняя оценка #0. `artifacts/results-review/stockfish.log`.
- `build/stockfish-test`: **exit 0**, уровни 1–8 за оба цвета с восстановлением,
  child ru_maxrss 136248 KiB на amd64; `offline-stockfish.log`.
- Исходный GTK smoke: **exit 0**, input/правила/выбор/flip/promotion/анимация/
  стили/диалоги/resize; `baseline.log`, `baseline/native-*.png`.
- Прежние offline GTK-сценарии: **exit 0**, включая ожидаемый SIGKILL 137
  и последующее восстановление; `offline.log`, `offline/`.
- Новый GTK smoke: **exit 0**. Синтетические win/loss/stalemate; настоящие
  GTK-клики Qd1–d7 на копии исходного 38-ply сеанса; автоматический результат;
  кнопка «Разбор», частичные реальные оценки, отмена/возобновление, четыре
  кнопки навигации и клик по аннотированному ходу; возврат к исходной конечной
  доске и relaunch; отдельная реальная оценка синтетического зевка ферзя;
  переход на фиктивный online ID с отменой/reap и запретом анализа.
  `native-final.log`, `native/`. Это UI-фикстуры без внешней сети и авторизации,
  а не утверждение об аутентифицированной игре Lichess.

Просмотрены нативные снимки: `native/result-win/result-win.png`,
`native/result-loss/result-loss.png`, `native/result-stalemate/result-stalemate.png`,
`native/mate-review/mate-final-board.png`, `mate-win.png`, `review-partial.png`,
`review-mate.png`, `review-return.png`, `native/review-tactic/review-blunder.png`.
Внешняя X11-автоматизация и HTML не использовались: штатный internal capture
читает отрисованное GTK-окно. Для снимка доски перекрывающее окно результата
временно скрывается, затем снова показывается; кадры не дорисовываются.

`scripts/container.sh env MACHESS_PACKAGE_OUTPUT=artifacts/review-package scripts/package.sh`
— **exit 0**, повторно 12/12 suites; новый пакет
`artifacts/review-package/machess_0.1.0_amd64.deb`, около 2.1 МБ, Architecture
**amd64**. Лог: `artifacts/results-review/package.log`. Это desktop GTK2
fallback, не ARM/Hildon-пакет. SHA-256 исходного mate save/PGN, мандарина,
LICENSE и двух прежних .deb проверены без изменений:
`sha256sum -c artifacts/results-review/preserved.sha256`, **exit 0**.

Нативная cancellation-проверка дополнительно переключает online сразу после
запуска анализатора, без зависимости от того, успеет ли быстрый Stockfish
завершить короткий synthetic game до следующего smoke tick. Точечный запуск
`xvfb-run -a build/machess --offline-smoke=review-online --screenshot-dir=artifacts/results-review/native/review-online`
в ограниченном контейнере — **exit 0**, `immediate-cancel.log`; пакет после
этого пересобран, повторно 12/12 suites.

Отдельная нативная регрессия `--offline-smoke=result-save-error` реально
закрывает запись в своём временном каталоге (0500, непривилегированный UID),
пытается перевернуть завершённую партию и проверяет строку, выбранную настоящим
Cairo render path. Сначала **exit 1**: результат скрывал ошибку сохранения
(`save-error-before.log`). После исправления **exit 0** (`save-error-green.log`):
ориентация при сбое сохранена, ошибка видна, разрешённая повторная попытка
очищает ошибку, история не меняется. Снимок:
`native/result-save-error/result-save-error.png`. Фикстура включена в общий
новый smoke для непривилегированного запуска; под root она явно пропускается,
поскольку chmod не запрещает root запись. Нативные успешные сценарии
установленного приложения под root выполняются полностью. Итоговый пакет
после этой правки пересобран, **12/12 suites**, exit 0.

`scripts/verify-review-installed.sh` — **exit 0** на окончательном пакете.
В новом ограниченном контейнере без сети установлено именно новое .deb;
исходное дерево не смонтировано. Выполнены штатный native GTK smoke,
9 прежних offline-сценариев (включая ожидаемый SIGKILL 137 и восстановление)
и 7 новых result/review-сценариев с настоящим Stockfish, 40 позициями партии
20.Qd7#, навигацией, отменой и relaunch. Permission-denial fixture под root
явно пропущена; её непривилегированный RED/GREEN описан выше.
Лог: `artifacts/results-review/installed.log`; снимки установленной программы:
`artifacts/results-review/installed/`, включая
`review/mate-review/mate-win.png`, `review-mate.png`, `review-return.png`,
`review/result-loss/result-loss.png`, `review/result-stalemate/result-stalemate.png`,
`review/review-tactic/review-blunder.png`.
Дополнительные прямые cp-примеры для «Неточность» и «Ошибка» также исполнены:
`ninja -C build -j2 evaluation-test && build/evaluation-test`, exit 0,
`artifacts/results-review/category-thresholds.log`.

Оставшиеся непроверенные области: авторизованное завершение/сохранение и разбор
реальной Lichess Board API партии (учётные данные не предоставлялись),
сборка ARM/Hildon и ресурсы/скорость на настоящем Maemo Leste/N900. Новый
online flow проверен только официально совместимыми локальными JSON/HTTP
фикстурами и native-переходом на фиктивный ID. Настоящие lc0/Maia по-прежнему
не проверены; послематчевый анализ использует отдельный настоящий Stockfish.
Короткий бюджет даёт приблизительные категории, не глубокий окончательный
шахматный вердикт; результаты кешируются в памяти и после перезапуска считаются
заново. PKCE остаётся прежним отдельным ограничением; безопасный token-file
flow не изменялся.

## Porcelain checkmate slice (2026-11-28)

Approved `design/checkmate-motion/reference-render.py`, style0: nine irregular
Voronoi regions of the existing king raster, cached for all three sets and both
colors. No SVG parsing or alpha-bound scan per frame. Brief anticipation,
nonlinear spread/lift, quadratic fall, per-shard rotation, late fade and alpha
shadow use monotonic time. Soft reduces movement/rotation; off skips the effect.
The last move lands before the effect, and the result dialog waits for it.
Only a newly applied local/bot mate or a newly confirmed server mate after an
observed live game starts it. Initial completed online games, restored saves,
checks, draws and review navigation do not. Flip/new game/review cancel the
visual state and deferred dialog. No king removal or save rewrite for the effect.

Test-first model RED: `artifacts/mate-red.log`; native linkage RED for the new
render path: `artifacts/mate-native-red.log`. GREEN: `artifacts/mate-tests.log`
(12/12 suites), `artifacts/mate-native.log` (six native scenarios, exact raster
reconstruction 6x9, cancellation and offline server-shaped NDJSON fixtures),
`artifacts/mate-review-regression.log` (all eight results/review scenarios,
including real Stockfish 20.Qd7# review). Commands, exit 0:

```
scripts/container.sh scripts/input-motion-smoke.sh
scripts/container.sh scripts/results-review-smoke.sh
scripts/container.sh meson test -C build --print-errorlogs --num-processes 2
```

Real GTK2/Xvfb 800x480 frames are in `artifacts/input-motion/native/`.
`artifacts/input-motion/porcelain-native.mp4` is an 8fps preview assembled from
native window captures (capture overhead makes it a sampled preview, not a
performance measurement). Compared with the approved study and v3 PNGs: native
400px centered board, player panel left, moves right, native compact header,
no fake OS chrome. Desktop fallback only; no Maemo hardware/authenticated
Lichess claim.

## Keyboard and native fullscreen slice (2026-11-28)

Board-focused coordinate editing supports case-insensitive square+Enter,
full UCI command+Enter (optional q/r/b/n) and keypad Enter. Typing never commits
or selects a piece. Arrows move a dashed focus cursor in visual directions,
including flip and edge clamp; Enter invokes the pointer selection/promotion
path. Invalid/illegal full commands are checked before selection/submission.
Backspace only edits, Escape clears coordinates/source before fullscreen exit.
Tab/ShiftTab and review Left/Right/Home/End/Escape retain native behavior.
The board handler requires board focus and rejects modal grabs. Native entries,
color selection and file chooser dialogs retain their own typing and shortcuts.
Bot-side, terminal, online pending/other-turn guards use the shared input gate;
live online still cannot start either engine or review.

Fullscreen uses gtk_window_fullscreen/unfullscreen, with menu, Ctrl+Enter,
F11 and legacy F6. Actual state and persisted `[window] fullscreen=true/false`
come from window-state-event; a request alone never sets the actual flag.
Native menu scrolling keeps the pointer exit reachable at 800x480. On Hildon,
where the WM may hide its app-menu chrome in fullscreen, a compact native
exit/menu row appears only in confirmed fullscreen. Review's «К доске» returns
to it. This Hildon path is provided but not compiled on this GTK2 development
host. No fake OS bar is drawn and no game/engine operation is invoked by
fullscreen requests or state updates. Session save and preferences are separate.

Test-first parser/state RED: `artifacts/keyboard-red.log`; native behavioral RED:
`artifacts/keyboard-native-red.log` (e2 Enter did not select). Focused GREEN:
`artifacts/keyboard-tests.log` (12/12), `keyboard-native.log`,
`keyboard-focus.log`, `keyboard-baseline.log`, `fullscreen-request.log`,
`fullscreen-wm.log`. Real GTK events are dispatched through GtkWindow's focus
path; promotion buttons are activated by keyboard, not by committing a chosen
move directly. Color/file native fields also exercised. The WM scenario waits
for real window-state-event and checks GDK_WINDOW_STATE_FULLSCREEN, actual
800x480 allocation, centered 400px board, pointer exit, preference roundtrip,
and identical saved-session bytes before/after cursor/fullscreen actions.
Bare Xvfb separately checks that an unhonored request is not reported/persisted
as success. Native screenshots show typed coordinates, distinct source/cursor,
flipped board, review and actual fullscreen.

Final visual regression: the faded king now stays visually absent behind the
result until dismissal/cancellation, then the intact static king returns.
`artifacts/input-motion/hold-red.log` records the behavioral failure before this
fix; `hold-green.log` and `final-native.log` pass. Visible dialog screenshots use
root-window capture: X11 pixels read from an obscured client drawable are
undefined. The fullscreen exit scenario waits for WM mapping, captures the real
visible menu, and exits with an X11 button event (`gtk_test_widget_click`).
`native/fullscreen/fullscreen-exit-menu.png` shows the reachable native control,
not a synthetic crop/HTML render. `mate-held.png` is a full Xvfb desktop capture;
board/animation and restored static board captures remain native 800x480.

Final executed verification (all Docker runs limited to 2 CPU / 2 GiB / no swap,
Ninja -j2; verification containers have no external network):

- `scripts/input-motion-verify.sh` — exit 0: 12/12 suites, real Stockfish 15.1
  levels 1–8 for both colors, real 40-position original-game review, baseline,
  nine offline GTK scenarios (expected SIGKILL 137 then successful restore),
  eight result/review GTK scenarios, six mate scenarios, keyboard and both
  bare-Xvfb/real-WM fullscreen. Logs in `artifacts/input-motion/`.
- Final visual follow-up `final-native.log` — exit 0 with actual Openbox state
  and X11 pointer exit; `final-tests.log` — 12/12, exit 0. Minimum-size keyboard
  screenshot additionally exercises 640x400; feedback uses the coordinate
  footer so it does not overlap clocks (`resize-keyboard.log`, exit 0).
- `scripts/container.sh env MACHESS_PACKAGE_OUTPUT=artifacts/input-package scripts/package.sh`
  — exit 0, again 12/12 suites; `package.log`. Final desktop GTK2 amd64 package
  `artifacts/input-package/machess_0.1.0_amd64.deb`, SHA-256
  `1a361d81a82b223a4d06c27a2c2204ba07d340dd519e462fa3342e2dc1e89872`.
- `scripts/verify-input-installed.sh` — exit 0: this exact .deb installed in a
  fresh bounded container, no source tree mounted. Baseline, all prior offline
  and result/review flows, mate/cancellation/restore/off/soft, native keyboard
  entry/color/file-dialog focus, promotion, live-online fixture guards, review
  navigation, and actual 800x480 fullscreen/exit all passed. Permission-denial
  fixture explicitly skipped under root; it passed in the unprivileged source
  run. Log `installed.log`; real window-state/GDK confirmation is printed there.
- `sha256sum -c tests/input-preserved.sha256` — exit 0: mandarin icon, LICENSE
  and original 38-ply save unchanged. Engine/offline/session/review/evaluation/
  client/protocol source files also unchanged from 0488d54.

An initial additional real-Stockfish probe did stop at six evaluated positions:
«Движок не вернул точную оценку». The bounded 350ms analysis correctly retained
partial results instead of inventing a score. Preserved log:
`review-stockfish-first.log`. Independent recheck and the complete verification
repeat passed with all 40 positions; installed-package review also passed.
No engine limits, score validation or review implementation were weakened.
This existing short-budget analysis can require «Повторить»; it is not a claim
of guaranteed deep engine evaluation.

Final installed native artifacts:
`installed/input/keyboard/keyboard-typed.png`, `keyboard-cursor.png`,
`keyboard-flipped.png`, `keyboard-resized.png`, `keyboard-review.png`;
`installed/input/fullscreen/fullscreen-wm.png`, `fullscreen-exit-menu.png`;
`installed/input/motion-expressive/frame-*.png`, `mate-held.png`, `mate-board.png`.
`porcelain-native.mp4` samples actual installed-window frames at 8fps, then
shows the real held-result screen (root cropped to its 800x480 app region)
and the static board after dismissal. No interpolated artwork or HTML footage;
this is a discrete visual preview, not a device performance benchmark.

Still unverified: real ARM/Hildon build and Maemo Leste/N900 behavior/performance,
authenticated Lichess play/terminal stream with user credentials, real Maia/lc0.
Fullscreen verified on desktop GTK2/Xvfb/Openbox only. No PGN, undo, sounds or
other speculative features added. No host package/service/auth changes, no push.

## Optional board-wide king burst (2026-11-28)

Добавлен отдельный сохраняемый `[appearance] mate_effect=porcelain|burst`:
«Оформление → Движение → Мат → Фарфор / Разлёт». Отсутствующий/неверный ключ
оставляет утверждённый Porcelain01 DEFAULT. Общие motion/duration не меняются;
off отключает эффект, soft сохраняет прежний сдержанный фарфор.

Разлёт использует 24 кэшированных неровных фрагмента выбранного короля/цвета/набора,
детерминированные траектории по монотонному времени и нормированным координатам
доски. Экранные цели покрывают четыре четверти даже от угла. Это Cairo overlay
после неподвижных фигур, с clip по доске до translate/scale/rotate, без вспышек,
звука, тряски камеры, покадрового SVG или создания больших поверхностей.
Дополнительный bounded raster cache: 6×24×90×90×4 = 4 665 600 байт.

Сохранён существующий gate нового подтверждённого мата и ожидание приземления
последнего хода. Окно результата ждёт угасания; король скрыт до его закрытия.
Flip/new game/review/settings/close очищают слой и отложенный результат. Для
settings/close добавлено явное cancel_mate. Новых игровых команд, изменений
правил, FEN, фигур, истории или формата autosave нет. Подробности: docs/burst-motion.md.

Test-first evidence в artifacts/burst-motion/: config-red.log (runtime),
poses-red.log (отсутствующий API модели), native-red.log (отсутствующий GTK selector),
close-red.log (неочищенный deferred result). Соответствующие GREEN:
config-green.log, poses-green.log, extended-final.log. Дополнительный mutation check:
clip-mutation-red.log ожидаемо падает при временном отключении clip; рабочий clip
восстановлен перед GREEN/коммитом/полным прогоном/пакетом.

Фактически выполнены, все exit 0:

- scripts/burst-motion-verify.sh: повторяет scripts/input-motion-verify.sh целиком,
  затем 15 новых GTK-сценариев и MP4. 12/12 прежних suites; настоящий Stockfish 15.1
  для уровней/цветов и полного разбора исходной партии; baseline, offline/SIGKILL,
  results/review, Porcelain, keyboard, bare Xvfb и WM-confirmed fullscreen.
  Старые подробные логи: artifacts/input-motion/{build-tests,stockfish,
  review-stockfish,baseline,offline,review,native,preserved}.log.
  Новые: artifacts/burst-motion/{verify,native}.log.
- Новые GTK-сценарии: native selector/persistence, все наборы, белый и чёрный
  проигравший король через законный ввод, restore/review, off/soft, cancellation,
  ordinary check/resign/claimed draw, fixture gameFull/gameState/duplicate terminal,
  small/flipped/fullscreen и close. 240 offscreen Cairo-вариантов проверяют
  determinism, cap/partition, fade endpoint, четыре четверти, clip, пиксельно
  неизменные остальные фигуры, точное восстановление после cancel и неизменные
  байты уже завершённого autosave. Матрица использует доски 160/320/400/600px;
  реальные GTK окна — 800×480 (доска 400px) и 640×400 (320px).
- scripts/burst-package.sh: 12/12 повторно, отдельный amd64 deb в
  artifacts/burst-package/machess_0.1.0_amd64.deb, 2 562 972 байта;
  SHA-256 72da0709048b2385dd79ed30baa7abf087d4ccd60538d18a39e6f0f7317cebc3.
  Лог: artifacts/burst-motion/package.log; checksum: artifacts/burst-package/SHA256SUMS.
- scripts/verify-burst-installed.sh: этот deb установлен в свежих bounded
  контейнерах без дерева исходников; /usr/bin/machess и установленные SVG проходят
  все прежние native flows и все 15 burst-сценариев/240 raster cases. Лог:
  artifacts/burst-motion/installed.log. Permission-denial fixture под root явно
  пропущен; он прошёл в полном unprivileged source run.
- sha256sum -c tests/input-preserved.sha256 и -c
  artifacts/burst-motion/prior-packages.sha256: исходный save, Mandarin icon,
  LICENSE и все четыре прежних deb сохранены. Итоги в preserved.log и
  preserved-packages.log. Core/session/offline/engine/review/evaluation/protocol/
  client/http и исходные SVG не менялись относительно be9d942.

Все контейнеры: существующий machess-build:input, network=none, 2 CPU / 2 GiB,
без swap, Ninja -j2. Ни установки пакетов хоста, ни изменений сервисов/auth,
ни загрузки браузеров, ни внешней публикации/push не было.

Финальные нативные материалы из установленного пакета:
artifacts/burst-motion/burst-native.png и burst-native.mp4 (H.264, 800×480, 3.2s;
10 выборочных кадров эффекта, затем реальный результат и доска после закрытия).
MP4 timing — наблюдаемые интервалы PNG; два заключительных экрана удерживаются
по 0.8s. Результат — root capture, обрезанный до области приложения (0,0,800,480).
Это не интерполяция/HTML/старый Python prototype и не замер FPS устройства.
ffprobe и полное декодирование ffmpeg завершились exit 0; preview-probe.json,
preview.log и burst-native.json содержат параметры/происхождение кадров.
Прочие PNG: installed/native/{burst-small,burst-flipped,burst-fullscreen,
burst-geometric,burst-minimal,burst-black}; selector — burst-expressive/burst-selector.png.

Сопоставление с design/reference-v3/game.png/appearance.png/styles.png и HTML/
оригинальными paths/motion: при 800×480 сохранена центральная доска x=200,
400px, игроки слева и ходы справа. GTK desktop header — нативный, без дубликата
OS status bar. Фарфор, palette, piece assets, Mandarin icon и native controls
сохранены. ARM/Hildon/Leste/N900 сборка/поведение/FPS и авторизованный Lichess
не проверены; online gate проверялся только офлайн NDJSON fixtures, без аккаунта
и без сети. Новых заявлений об authenticated flow или device performance нет.

## Review UX (2026-11-28)

Добавлены шкала выбранной позиции, точность каждого цвета с покрытием,
нативная «Сводка» категорий и авторский значок качества в верхнем правом
экранном углу поля назначения. Шкала занимает отдельную полосу перед
координатами; при 800×480 доска остаётся 400px, x=200. При 640×400 доска
320px, шрифт точности компактнее. Серый столбик «?» и многоточие отличают
неоценённую позицию от равенства. На ply0 и до получения соседних оценок
значка нет. Flip пересчитывает геометрию и ориентацию шкалы.

Общий helper expectation задаёт Eб=1/(1+exp(-clamp(cp/300,-100,100))),
Eч=1−Eб; мат даёт 1 победителю и 0 проигравшему, включая mate0 с явным
цветом победителя, терминальная ничья — 0.5. Для хода L=max(0,Eдо−Eпосле),
A=100×(1−L). Точность — среднее A оценённых невынужденных ходов игрока.
Единственный законный ответ исключён из среднего, но входит в покрытие
и счётчик вынужденных. Пустое среднее показано тире; неполное покрытие
помечено «частично». Цвет берётся из воспроизведения стартового FEN.
Это приближённая оценка Machess, не формула Chess.com, не Elo и не
калиброванная вероятность. Модель может давать высокую точность в уже
проигранных позициях и не различает длину сохранённого форсированного мата.

Используются только кешированные результаты настоящего ограниченного
разбора Stockfish. Дополнительных поисков для рисования, облачных запросов,
квот по числу партий или новых движковых возможностей в human-online нет.
Неизвестные оценки не подменяются материалом/случайными значениями.
График не добавлен: категории доступны через компактную нативную сводку.
Байты сохранения и игровая ориентация сохраняются при просмотре; возврат
в игру убирает виджеты разбора. Повторного эффекта мата/модального результата нет.

Проверка продолжения после e25d98e:

- `scripts/review-ux-verify.sh` — exit 0: 12/12 suites, реальный Stockfish 15.1
  (39-ply mate, missed mate/queen blunder, оба цвета; уровни 1–8), baseline,
  offline/SIGKILL, 8 result/review GTK-сценариев, input/fullscreen, burst и
  240 Cairo raster cases. Логи в `artifacts/review-ux/`: build-tests, stockfish,
  offline-stockfish, baseline, offline, native, input, burst. Исходные test-first
  red/green evaluation/summary логи сохранены там же.
- `scripts/review-ux-package.sh` — exit 0, повторно 12/12; final binary с
  дополнительным fullscreen smoke. Пакет desktop amd64:
  `artifacts/review-ux-package/machess_0.1.0_amd64.deb`, 2 621 368 байт,
  SHA-256 `7fb7893bbff16305fa0a3edf5507a81457eac6912f188e899ef7ca5faf0f6e3e`.
  `package.log`, SHA256SUMS и его успешная проверка относятся к этому deb.
- `scripts/verify-review-ux-installed.sh` — финальный exit 0: dpkg install в
  свежем контейнере без дерева исходников, `/usr/bin/machess` и установленные
  SVG; 7 обычных result/review сценариев и дополнительный review-fullscreen.
  Openbox/GDK подтверждают fullscreen, доску 400px/x=200, мат, flip, отсутствие
  повторного результата и неизменные save bytes. `installed.log`, PNG в
  `installed/native/`, включая review-fullscreen/*.png; снимки проверены визуально.
  Permission-denial fixture под root явно пропущен; он прошёл в unprivileged
  source run. Сохранены два предыдущих отказа: installed-fixture-permissions-red.log
  (тестовый каталог 755 исправлен на 700) и installed-short-budget-red.log
  (Stockfish не дал точной оценки за конечный бюджет). Последний подтверждает
  реальное ограничение короткого анализа: иногда требуется «Повторить»;
  успешный повтор не означает гарантированного результата каждого поиска.
- `python3 scripts/review-ux-preview.py`, ffprobe и полное декодирование ffmpeg —
  exit 0. `review-ux-sampled.mp4`: H.264, 800×480, 10 fps контейнера видео,
  13.9s; семь настоящих GTK снимков pending/partial/white/black/flip/mate/return,
  удерживаемых примерно по 2s. Это не continuous capture, не интерполяция и
  не измерение FPS устройства. Происхождение: review-ux-sampled.json/frames.txt;
  параметры: preview-probe.json, decode: preview-decode.log.
- Проверки `tests/input-preserved.sha256` и прежних пакетов из
  `artifacts/burst-motion/prior-packages.sha256` — exit 0, preserved*.log:
  исходный save, Mandarin icon, LICENSE и прежние deb сохранены.

Снимки native/mate-review/ проверены визуально: 800×480 и 640×400,
переворот, #0, неизвестная позиция, сводка; также review-tactic/review-blunder.png.
Сопоставлены game/appearance/styles PNG, HTML и оригинальные piece paths/motion
из design/reference-v3. Доска центрирована, отдельная шкала не перекрывает
ранги/текст, проценты при 640×400 читаются полностью, значок вне центра фигуры.
Native GTK header не дублирует системную панель reference HTML.

Все build/install контейнеры — существующий machess-build:input, network=none,
2 CPU / 2 GiB, без swap, Ninja -j2. Не проверены ARM/Hildon/Leste/N900,
производительность устройства и authenticated Lichess. Online fairness проверена
только локальными fixtures; реальные аккаунт/токен/онлайн-партия не использовались.

## GitHub updater and CI (0.2.0)

Implemented isolated asynchronous GitHub Releases checks, persisted startup
cooldown/preference, native GTK/Hildon updates action, exact platform/ABI manifest
selection, private verified package cache, cancellable download and bounded Debian
metadata validation. Explicit GIO Debian MIME-handler dispatch replaces any need
for an app-owned privileged installer. No Lichess HTTP/auth state is shared.
Native fixture smoke checks byte-identical durable game state after updates.

`VERSION` feeds Meson/binary, Debian metadata and package/release contracts. Hosted
CI defines desktop and required-Hildon Leste amd64/armhf builds, native fixture
smokes, package/ELF validation, artifact logs and a complete-matrix DRAFT-only
release gate. See RELEASES.md for exact commands, trust boundaries and limitations.

Local evidence is under `artifacts/updates-ci/`. Desktop GTK2 fallback verification
is not Hildon/device verification. No ARM images were built locally, no Actions run
was started and no repository publication/tag/release occurred. Parent must push,
inspect the actual hosted run (including archive signature/key validity and armhf
emulation timing), test a real Leste device/package handler, and separately approve
publishing a reviewed draft. Authenticated Lichess and live release download/install
remain unverified; deterministic successful updates use inert localhost fixtures.

Executed local results: all 14 Meson suites pass, including the prior 12 suites;
4 supplemental CI/real-deb assembly tests pass. A fresh `git archive` build also
passes 14/14 plus both native updater fixtures. Source-free desktop installation
in a fresh network-isolated existing build container passes both updater fixtures;
no real package handler is called. Native game/offline/input/motion/fullscreen
regressions pass (the intentional crash exits 137 and is then resumed). Compiler
ABI mismatch configuration is explicitly rejected with exit 1. Actual public
GitHub updater observation returns «Пока нет релизов» without credentials.

Final evidence: `artifacts/updates-ci/13-return-repaint.log`,
`14-final-installed.log`, `08-clean-checkout.log`, `04-ci-green.log`,
`09-abi-summary.log`, `10-final-package.log`, native PNGs under `native/` and
`installed/`. The delivered desktop package is
`packages/machess_0.2.0_desktop_amd64.deb`; its final-byte digest and size are in
`packages/machess-update.json`. The plain GTK desktop screenshot retains the
centered 400px board at 800x480 and native theme controls; it is not a Hildon/device
screenshot. Fixture windows visibly say «Локальная HTTP-проверка».

## Stockfish downloader UI and version selection

`EngineStore` is owned by `App` and defaults to
`$XDG_DATA_HOME/machess/engines` (same directory as `Uci::discover()`), with
`MACHESS_ARCH`; smoke runs keep generated state and `XDG_DATA_HOME` isolated.
`App::tick()` polls `EngineStore::tick()`, so the GTK thread never sleeps or
joins. The start-screen «Скачать Stockfish…» button and the engine settings
«Движок» section open the same native dialog: it checks the manifest, lists
versions newest-first with an «установлена» mark, downloads with progress and
cancel, verifies SHA256 in `EngineStore`, selects the version in `engines.ini`,
and reports «Готово» or the store error with «Повторить». The engine settings
dialog offers «Системный Stockfish» plus installed versions, keeps the manual
path chooser, persists the chosen version on apply, and warns with a download
offer if no engine exists when starting a game. If a game is saved without an
explicit executable, `Uci::discover()` prefers `MACHESS_STOCKFISH`, then the
selected/newest downloaded binary, then PATH and `/usr/games/stockfish`.
Production downloads use the fixed GitHub release manifest URL; the loopback
fixture endpoint is accepted only by smoke scenarios (`engines-download`) via
`tests/engines_fixture.py --gui`.

Verified locally: `meson test` 15/15 green (including updated engine discovery
checks in `engine-test`), and `scripts/offline-smoke.sh` green for all 11
scenarios, including the new `engines-download` GTK fixture (start-screen
button, manifest list, download to isolated data dir, «Готово», discovered
path, bot dialog version preselection and saved executable). Real GitHub
download, network cancellation on a slow device, Maemo Leste/Hildon ARM
build and N900 touch/CPU behaviour were not exercised here.
