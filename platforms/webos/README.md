# ZOVIO для LG webOS TV

В `app/` находится проект по схеме LG Hosted Web App. Локальная стартовая страница открывает `https://telegram-news.top/catalog?zovio=tv&zovio_platform=webos&zovio_version=0.1.0` в том же окне. Для этого не требуются Luna API. [Типы приложений webOS TV](https://webostv.developer.lge.com/develop/getting-started/web-app-types)

## Сборка IPK

Установите официальный webOS CLI 3.2.6 и Node.js 20 или новее. Выполните команды из корня репозитория в PowerShell. [Установка CLI](https://webostv.developer.lge.com/develop/tools/cli-installation)

```powershell
npm install -g @webos-tools/cli@3.2.6
ares-config -p tv
python -I platforms/validate.py
New-Item -ItemType Directory -Force artifacts/webos
ares-package --check platforms/webos/app
ares-package -o artifacts/webos platforms/webos/app
ares-package --info-detail artifacts/webos/app.zovio.webos_1.0.0_all.ipk
```

## Установка для тестирования

На телевизоре войдите в приложение **Developer Mode** с учётной записью разработчика LG, включите режим разработчика и запустите Key Server. На компьютере в той же сети добавьте телевизор через `ares-setup-device` и укажите его IP-адрес, порт `9922` и пользователя `prisoner`. Подставьте имя устройства вместо `TV_DEVICE`. Введите код с экрана телевизора при запросе `ares-novacom`. По истечении срока Developer Mode установленные таким способом приложения будут удалены при следующей перезагрузке. [Developer Mode на LG TV](https://webostv.developer.lge.com/develop/getting-started/developer-mode-app)

```powershell
ares-novacom --device TV_DEVICE --getkey
ares-device --system-info --device TV_DEVICE
ares-install --device TV_DEVICE artifacts/webos/app.zovio.webos_1.0.0_all.ipk
ares-launch --device TV_DEVICE app.zovio.webos
```

На целевой модели проверьте открытие HTTPS-страницы, вход в аккаунт, работу пульта и воспроизведение. Локальная проверка пакета CLI эти сценарии не проверяет.
