# Сборка ZOVIO

- [Windows](../platforms/windows/README.md)
- [LG webOS](../platforms/webos/README.md)
- [Samsung Tizen](../platforms/tizen/README.md)
- [API сайта](api-v1.md)

## Android и Android TV

Установите JDK 21 и Android SDK Platform 36. В каталоге `android` выполните команду.

```bash
./gradlew :app:testDebugUnitTest :app:lintDebug :app:assembleDebug
```

В Windows запустите `gradlew.bat` с теми же параметрами. Готовый `app-debug.apk` появится в `android/app/build/outputs/apk/debug/`. Для стенда укажите `-Pzovio.siteOrigin=https://<домен-стенда>`.

У отладочной сборки идентификатор `app.zovio.android.debug`. Для обновления установленного APK подпишите новую сборку тем же ключом и увеличьте `versionCode`.

## Выпуск новой версии

Укажите новый номер версии в оболочках и опубликуйте релиз в `Therealwh/ZOVIO` с тегом вида `v0.1.1`. При сборке телевизионных пакетов также увеличьте версию в соответствующем манифесте.

- Windows — `ZOVIO.exe`
- Android и Android TV — `ZOVIO-debug.apk`
- LG webOS — `app.zovio.webos_<версия-пакета>_all.ipk`
- Samsung Tizen — `ZOVIO.wgt`

Загрузите только проверенные сборки и приложите `SHA256SUMS.txt`. Сайт учитывает обычные опубликованные релизы и ищет в них файл для устройства зрителя.
