# ZOVIO

ZOVIO использует общий адаптивный сайт `telegram-news.top`. Оболочка Android открывает каталог, поиск, плееры, вход и регистрацию внутри приложения. Телевизионные оболочки открывают каталог с параметром `zovio=tv`, который включает телевизионный режим на обновлённом сайте.

[Контракт API](docs/api-v1.md)

## Единая веб-платформа

- [Windows — запуск и сборка ZOVIO.exe](platforms/windows/README.md)
- [Samsung Tizen — сборка и подпись WGT](platforms/tizen/README.md)
- [LG webOS — сборка и установка IPK](platforms/webos/README.md)

## Сборка Android

Для сборки нужны JDK 21 и Android SDK Platform 36. Выполните команду в каталоге `android`.

```bash
./gradlew :app:testDebugUnitTest :app:lintDebug :app:assembleDebug
```

В Windows используйте `gradlew.bat`. Сборка создаёт универсальный `app-debug.apk` в `android/app/build/outputs/apk/debug/`. Минимальная версия Android — 7.0 (API 24). Для стенда задайте `-Pzovio.siteOrigin=https://<домен-стенда>`.

Отладочный пакет `app.zovio.android.debug` можно установить рядом с обычной версией приложения. Android TV запускает оболочку через отдельную точку входа. Вход, регистрация и избранное работают через веб-сессию ZOVIO.

При просмотре через Vibix сайт сохраняет позицию фильма или распознанной серии в аккаунте. На другом устройстве карточка показывает время остановки и номер серии, если он известен. Перемотка выполняется в плеере вручную.
