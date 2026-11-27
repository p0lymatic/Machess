# Machess

Нативный клиент Lichess для **Maemo Leste**: C++17, GTK2/Hildon, Cairo,
libcurl и JSON-GLib. Шахматное ядро без движка, локальная игра вдвоём,
человеческий Board API, три набора фигур, три вида доски и анимация.
Исходная лицензия MIT: [LICENSE](LICENSE). Фигуры: [THIRD_PARTY.md](THIRD_PARTY.md).

Изолированная сборка на desktop (Docker, до 2 CPU / 2 GiB, Ninja -j2):

```sh
scripts/container.sh scripts/build.sh
scripts/container.sh scripts/smoke.sh
scripts/container.sh scripts/package.sh
scripts/verify-installed.sh  # Проверка desktop amd64 пакета без исходников
```

`build/machess`, пакет `artifacts/machess_0.1.0_amd64.deb`,
нативные снимки `artifacts/native-*.png`. Первый вызов создаёт Debian build image;
хостовые пакеты и сервисы не меняются. Окно запускается в контейнере под Xvfb.
Для обычного запуска на системе с GTK2: `build/machess`.

На Leste с установленными зависимостями разработки:

```sh
scripts/build.sh -Dhildon=enabled
scripts/package.sh -Dhildon=enabled
```

Пакет собирается для архитектуры среды сборки. Нужна нативная Leste-среда
для пакета устройства; desktop-пакет не является ARM-сборкой.
`debian/` содержит путь сборки с debhelper и обязательным Hildon.

Локальная партия доступна сразу. Два клика — ход; повторный клик, правая кнопка
или Escape — снять выбор. Превращение выбирается в нативном диалоге.
Меню открывает Lichess, оформление, переворот и действия партии.
Колесо прокручивает запись ходов. Никакого анализа или подсказок движка нет.

Для Lichess создайте личный токен с `board:play` и `challenge:write` через
внешний браузер. Сохраните его вне репозитория в своём файле с правами `0600`.
Откройте файл через меню Lichess либо `machess --token-file=/путь/к/файлу`.
Не вставляйте токен в чат, аргументы командной строки или исходники.
Токен не сохраняется приложением и не выводится в журнал.
OAuth PKCE пока не реализован; выбран разрешённый вход через закрытый файл.
Активные партии открываются из списка. Доступны обычные вызовы 15+10 без рейтинга,
принятие входящих рапид/классических вызовов, ничья и подтверждаемая сдача.

Проверены desktop GTK2 fallback, localhost HTTP-фикстуры и живой ответ HTTP 401
без токена. Авторизованная игра Lichess, Hildon-сборка и устройство Maemo Leste
**не проверены**. Точные результаты и ограничения: [IMPLEMENTATION.md](IMPLEMENTATION.md).
