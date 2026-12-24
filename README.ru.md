# Serious Sam: Siberian Mayhem Achievement Enabler

Форк [SamCollection_ModAchievementsEx](https://github.com/flashintv/SamCollection_ModAchievementsEx), адаптированный для Steam-версии Serious Sam: Siberian Mayhem.

[English](README.md)

## Как использовать

Скачайте нужный лаунчер из [downloads](downloads/) и поместите его в папку игры `Bin\x64`:

- **SamSM_Unrestricted_ModAchievementsEx.exe** — игра с модами Workshop и достижениями Steam; возвращает экран **Прочее → Достижения**.
- **SamSM_ModAchievementsEx.exe** — обычная версия игры с поддержкой достижений при использовании встроенных читов.

В свойствах игры Steam укажите в параметрах запуска полный путь к лаунчеру и `%command%`. Замените путь на расположение своей библиотеки:

```text
"D:\SteamLibrary\steamapps\common\Siberian Mayhem\Bin\x64\SamSM_Unrestricted_ModAchievementsEx.exe" %command%
```

Запускайте игру через Steam. Для другого режима измените имя лаунчера в параметрах запуска. Не переименовывайте сами EXE: по имени определяется режим игры.

## Информация о лаунчере

Каждый EXE содержит библиотеку мода; отдельно устанавливать DLL не нужно. При запуске библиотека извлекается во временный файл и загружается игрой, а после штатного выхода удаляется. При аварийном завершении лаунчера временный файл может остаться.

Проверено на Windows x64, Steam-сборка **10392717** (движок 628492). После обновления игры мод может потребовать адаптации.

## Информация о проекте

Мод возвращает обработку достижений в версии с модами и изменяет проверки встроенных читов. Экран достижений отображает существующий прогресс Steam. Для работы нужен Steam.

Оба режима запускались через Steam; экран достижений и прокрутка проверены, а правки для читов — в режиме DryRun. Фактическая выдача нового достижения Steam не проверялась.

В релизных EXE нет отладочного HTTP-моста. Отдельная сборка для разработчика доступна в исходниках. Файлы не подписаны; антивирусы могут реагировать на изменение работы игры.

## Сборка

Для сборки `SamCollection_ModAchievementsEx.sln` в `Release|x64` необходимы Visual Studio/MSVC v145, MSBuild, Windows SDK и Steamworks SDK. Получите Steamworks SDK отдельно у Valve. Заголовки разместите в `dll/thirdparty/steamworks/steam`, а `steam_api64.lib` — в `dll/thirdparty/steamworks`. В Developer Command Prompt для Visual Studio выполните `MSBuild.exe SamCollection_ModAchievementsEx.sln -p:Configuration=Release -p:Platform=x64`.

## Благодарности

- Оригинальный проект: [flashintv / SamCollection_ModAchievementsEx](https://github.com/flashintv/SamCollection_ModAchievementsEx)
- Сканирование сигнатур: learn_more
- Авторы и участники [SafetyHook](https://github.com/cursey/safetyhook) и [Zydis](https://github.com/zyantific/zydis)
- Croteam и Timelock Studio за Serious Sam: Siberian Mayhem
- Помощь в разработке: OpenAI Codex (ChatGPT)

Неофициальный фанатский проект, не связанный с Croteam, Timelock Studio или Valve. Перед распространением следует проверить разрешения оригинального проекта и условия сторонних компонентов.
