# ZOVIO для Windows

Запустите `ZOVIO.exe` из папки сборки. Приложение предназначено для Windows 10 и 11 x64 и требует Microsoft Edge WebView2 Runtime. При необходимости установите среду выполнения. [Загрузка Evergreen Runtime](https://developer.microsoft.com/microsoft-edge/webview2/#download-section)

Панель окна позволяет вернуться назад, перейти вперёд или на главную, обновить страницу и проверить версию приложения. F6 переводит фокус между панелью и сайтом. Alt+← и Alt+→ листают историю, F5 обновляет страницу, F11 переключает полноэкранный режим, Esc возвращает обычное окно. Настройки окна хранятся в `%LOCALAPPDATA%\ZOVIO`.

## Сборка

Нужны Visual Studio 2022 Build Tools с компилятором C++, Windows SDK и [пакет Microsoft.Web.WebView2 1.0.2903.40](https://www.nuget.org/packages/Microsoft.Web.WebView2/1.0.2903.40). Распакуйте пакет SDK в отдельный каталог. Из командной строки разработчика x64 запустите:

```bat
platforms\windows\build.cmd C:\path\to\webview2-sdk
```

Скрипт создаёт `ZOVIO.exe` и `WebView2-LICENSE.txt` в `artifacts/windows-x64`. При распространении сохраняйте уведомление о лицензии рядом с приложением.
