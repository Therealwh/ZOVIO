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

Отладочная сборка использует `app.zovio.android.debug`, релизная — `app.zovio.android`.

Для подписанного релиза передайте `ZOVIO_KEYSTORE` (путь к файлу PKCS12), `ZOVIO_STORE_PASSWORD`, `ZOVIO_KEY_ALIAS` и `ZOVIO_KEY_PASSWORD` как переменные окружения. Ключ и пароль храните вне Git. Выполните `gradlew.bat :app:lintRelease :app:assembleRelease` в Windows или `./gradlew :app:lintRelease :app:assembleRelease` в Linux и macOS. Подписанный файл появится в `android/app/build/outputs/apk/release/app-release.apk`. Перед публикацией проверьте его через `apksigner verify --verbose --print-certs` и сверьте отпечаток с предыдущим релизом.

При каждом выпуске увеличивайте `versionCode` и сохраняйте релизный идентификатор и ключ подписи. Для локальной проверки обновления можно передать `-Pzovio.versionCode=<номер>`.

## Выпуск новой версии

Укажите новый номер версии в оболочках и опубликуйте релиз в `Therealwh/ZOVIO` с тегом вида `v0.1.1`. При сборке телевизионных пакетов также увеличьте версию в соответствующем манифесте.

- Windows — `ZOVIO.exe`
- Android и Android TV — `ZOVIO.apk`
- LG webOS — `app.zovio.webos_<версия-пакета>_all.ipk`
- Samsung Tizen — `ZOVIO.wgt`

Загрузите только проверенные сборки и приложите `SHA256SUMS.txt`. Сайт учитывает обычные опубликованные релизы и ищет в них файл для устройства зрителя.
