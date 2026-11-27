# Machess: результат

Рабочий нативный C++17 GTK2/Cairo MVP реализован и выполнен в Debian-контейнере.
5/5 тестовых наборов, Xvfb GTK smoke и запуск установленного .deb: exit 0.
Живой TLS-запрос без токена: /api/account → HTTP 401.

- Бинарник: `build/machess`
- Пакет: `artifacts/machess_0.1.0_amd64.deb`
- Нативный снимок: `artifacts/native-game.png`
- Отчёт, команды, ограничения, история этапов: `IMPLEMENTATION.md`

Leste/Hildon/ARM и авторизованный Lichess не проверялись. OAuth PKCE заменён
разрешённым входом через личный файл 0600. LICENSE и remote history сохранены.
Публикацию не выполнял; GitHub/Forgejo push оставлен родителю после review.
