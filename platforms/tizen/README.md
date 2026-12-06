# ZOVIO для Samsung Tizen

В `app/` находится проект с профилем `tv`. Локальная стартовая страница открывает `https://telegram-news.top/catalog?zovio=tv&zovio_platform=tizen&zovio_version=0.1.0` в том же окне. В манифесте разрешена навигация на `telegram-news.top` и указан точный HTTPS-источник. Приложение не запрашивает привилегии Tizen.

## Сборка пакета для устройства

Установите Tizen Studio с Web CLI, Samsung TV Extension и Samsung Certificate Extension. В Certificate Manager создайте профиль **Samsung → TV** с сертификатом автора и сертификатом распространителя, в который включён DUID тестового телевизора. Для этого нужна учётная запись разработчика Samsung. [Подпись приложений Samsung](https://developer.samsung.com/smarttv/develop/getting-started/setting-up-sdk/creating-certificates.html)

Из корня репозитория в PowerShell выполните команды. Замените `PROFILE_NAME` на имя профиля.

```powershell
python -I platforms/validate.py
tizen build-web -- platforms/tizen/app
tizen package -t wgt -s PROFILE_NAME -- platforms/tizen/app/.buildResult
New-Item -ItemType Directory -Force artifacts/tizen
Copy-Item platforms/tizen/app/.buildResult/*.wgt artifacts/tizen/
```

Если CLI не видит профиль, укажите путь к `profiles.xml` через `tizen cli-config -g "default.profiles.path=ПУТЬ"`. После включения Developer Mode подключите телевизор в Device Manager и выберите **Permit to install applications**. Подставьте имя устройства из `sdb devices` и имя выходного файла вместо `PACKAGE.wgt`.

```powershell
tizen install -s TV_DEVICE --name PACKAGE.wgt -- artifacts/tizen
tizen run -s TV_DEVICE -p zovioTz001.ZOVIO
```

Проверка исходников работает без SDK. Для запуска на телевизоре нужен WGT, подписанный профилем Samsung TV для этого устройства. На целевой модели проверьте открытие HTTPS-страницы, вход в аккаунт, работу пульта и воспроизведение. Samsung ведёт отдельную программу Hosted Applications для партнёрской группы Seller Office. Этот проект использует локальную стартовую страницу в WGT и политику навигации Tizen. [CLI Samsung](https://developer.samsung.com/smarttv/develop/getting-started/using-sdk/command-line-interface.html) · [Политика навигации Tizen](https://github.com/Samsung/tizen-docs/blob/master/docs/application/web/reference/config-xml.md#tizen-navigation-policy) · [Тестирование приложений Samsung](https://developer.samsung.com/smarttv/develop/faq/application-testing.html)
