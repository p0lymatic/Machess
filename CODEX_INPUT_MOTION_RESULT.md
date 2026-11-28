Реализованы два запрошенных среза поверх 0488d54: Porcelain 01, затем клавиатура и нативный fullscreen.

Porcelain: девять неровных кэшированных фрагментов настоящего изображения короля, anticipation/lift/fall/rotation/fade, soft/off и длительность. Только новый реально сыгранный/подтверждённый мат; без эффекта при шахе, ничьей, восстановлении, открытии уже завершённой online-партии или review. Последний ход сначала приземляется, результат ждёт эффект. Исчезнувший король не вспыхивает за результатом; закрытие/отмена возвращает статическую фигуру. Логический король и save остаются целыми. Flip/new game/review отменяют эффект.

Клавиатура при фокусе доски: e2 Enter / e4 Enter, e2e4 Enter, q/r/b/n, KP Enter, Backspace, Escape, стрелки по экрану при обеих ориентациях. Источник и курсор различаются. Используется общий с мышью legal/promotion path. Проверены bot-side, ended, pending-online/other-turn guards, native underpromotion и отсутствие анализа live online. Tab и review Left/Right/Home/End/Escape сохранены. Настоящие GTK entry, color selection и file chooser получают свой ввод.

Fullscreen: меню, Ctrl+Enter, F11, legacy F6, приоритет Escape и pointer exit. Флаг и сохранение настройки зависят от window-state-event. Проверен настоящий GDK fullscreen state под Openbox, 800×480 и центральная доска 400×400; отдельный bare-Xvfb тест подтверждает, что неподдержанный запрос не считается успехом. Save до/после курсора/fullscreen совпадает побайтово. Нативный Hildon exit/menu row предусмотрен на случай скрытого WM chrome, но Hildon target здесь не собирался.

Исполненные команды:

```sh
scripts/input-motion-verify.sh
# exit 0: 12/12 suites, Stockfish 15.1 (8 уровней × 2 цвета),
# 40 позиций исходной партии 20.Qd7#, baseline/offline/results/review,
# новые mate/keyboard/fullscreen сценарии, сохранность исходников/артефактов.

scripts/container.sh env MACHESS_PACKAGE_OUTPUT=artifacts/input-package scripts/package.sh
# exit 0: итоговый .deb и повторно 12/12 suites.

scripts/verify-input-installed.sh
# exit 0: именно итоговый установленный пакет, без дерева исходников и сети;
# baseline, прежние offline/results/review, новые mate/keyboard/fullscreen,
# настоящие WM state + X11 pointer exit.

sha256sum -c tests/input-preserved.sha256
# exit 0: мандарин, LICENSE, исходный 38-ply save без изменений.
```

Финальная визуальная поправка после полного source-прогона также проверена: `artifacts/input-motion/final-native.log`, `final-tests.log` (12/12), `resize-keyboard.log`; затем вошла в проверенный пакет. Permission-denial fixture прошла непривилегированно; под root установленного пакета она явно пропускается. SIGKILL 137 в crash fixture ожидаемый, восстановление успешно.

Пакет: [machess_0.1.0_amd64.deb](artifacts/input-package/machess_0.1.0_amd64.deb), SHA-256 `1a361d81a82b223a4d06c27a2c2204ba07d340dd519e462fa3342e2dc1e89872`.

Нативные доказательства установленной программы:

- [Porcelain preview](artifacts/input-motion/porcelain-native.mp4): 800×480, около 3 секунд, дискретные настоящие кадры с результатом и возвратом к доске; не замер скорости устройства.
- [Фрагменты короля](artifacts/input-motion/installed/input/motion-expressive/frame-006.png), [целый король после закрытия результата](artifacts/input-motion/installed/input/motion-expressive/mate-board.png).
- [Ввод](artifacts/input-motion/installed/input/keyboard/keyboard-typed.png), [курсор](artifacts/input-motion/installed/input/keyboard/keyboard-cursor.png), [640×400](artifacts/input-motion/installed/input/keyboard/keyboard-resized.png).
- [Настоящий fullscreen](artifacts/input-motion/installed/input/fullscreen/fullscreen-wm.png), [видимый pointer exit](artifacts/input-motion/installed/input/fullscreen/fullscreen-exit-menu.png).
- Журналы: `artifacts/input-motion/{build-tests,review-stockfish,stockfish,baseline,offline,review,native,package,installed}.log`.

TDD RED/GREEN: `artifacts/mate-red.log`, `mate-native-red.log`, `keyboard-red.log`, `keyboard-native-red.log`, `artifacts/input-motion/hold-red.log`; зелёные проверки и подробности в [IMPLEMENTATION.md](IMPLEMENTATION.md).

Один первоначальный дополнительный Stockfish probe остановился на шести позициях без точной оценки за 350 мс: `artifacts/input-motion/review-stockfish-first.log`. Независимый повтор, полный повтор и установленный пакет завершили все 40 позиций. Код и лимиты анализа не ослаблялись; существующий короткий разбор иногда требует «Повторить» и сохраняет честные partial results.

Коммиты по порядку:

`503ea2a` → `b9a1fff` → `afcca0a` → `6fb68c7` → `2e5901d` → `054f815` → `fc6f184` → `915ae77`, затем отдельный документационный handoff.

Код engine/offline/session/review/evaluation/client/protocol, исходная партия, LICENSE и мандарин сохранены. Исходные пользовательские изменения CODEX_RESULT.md не тронуты. PGN, undo, звуки и сторонние функции не добавлены. Хостовые пакеты, службы и auth/config не менялись; push не выполнялся.

Непроверено: ARM/Hildon build и настоящее устройство Maemo Leste/N900, его скорость/память, авторизованная Lichess-партия/terminal stream, настоящий Maia/lc0. Это проверка desktop GTK2 fallback; online guards проверены локальными fixture, без учётных данных.
