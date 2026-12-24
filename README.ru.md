# Serious Sam: Siberian Mayhem Achievement Enabler

Форк [SamCollection_ModAchievementsEx](https://github.com/flashintv/SamCollection_ModAchievementsEx), адаптированный для Steam-версии Serious Sam: Siberian Mayhem.

[English](README.md)

## Как использовать

Скачайте нужный лаунчер из [releases](https://github.com/deftolka/SamSM_ModAchievementsEx/releases/tag/v1) и поместите его в папку игры `Bin\x64`:

- **SamSM_Unrestricted_ModAchievementsEx.exe** — игра с модами Workshop и достижениями Steam; возвращает экран **Прочее → Достижения**.
- **SamSM_ModAchievementsEx.exe** — обычная версия игры с поддержкой достижений при использовании встроенных читов.

Откройте свойства игры в Steam и укажите параметры запуска. Замените `<путь к библиотеке>` на диск и папку, где установлена ваша библиотека Steam.

Для игры с модами Workshop:

```text
"<путь к библиотеке>\steamapps\common\Siberian Mayhem\Bin\x64\SamSM_Unrestricted_ModAchievementsEx.exe" %command%
```

Для обычной версии игры:

```text
"<путь к библиотеке>\steamapps\common\Siberian Mayhem\Bin\x64\SamSM_ModAchievementsEx.exe" %command%
```

Например, если библиотека находится на диске D: в папке `D:\SteamLibrary`, замените `<путь к библиотеке>` на `D:\SteamLibrary`. Запускайте игру через Steam. Не переименовывайте EXE: по имени определяется режим игры.

## Информация о лаунчере

Каждый EXE содержит библиотеку мода; отдельно устанавливать DLL не нужно. При запуске библиотека извлекается во временный файл и загружается игрой, а после штатного выхода удаляется.

Проверено на Windows x64, Steam-сборка **10392717** (движок 628492). После обновления игры мод может потребовать адаптации.

## Информация о проекте

Мод возвращает обработку достижений в версии с модами и изменяет проверки встроенных читов. Экран достижений отображает существующий прогресс Steam. Для работы нужен Steam.

Оба режима проверены через Steam. Экран достижений и прокрутка работают; во время прохождения с модами достижения успешно выдавались.

## Благодарности

- Оригинальный проект: [flashintv / SamCollection_ModAchievementsEx](https://github.com/flashintv/SamCollection_ModAchievementsEx)
- Сканирование сигнатур: learn_more
- Авторы и участники [SafetyHook](https://github.com/cursey/safetyhook) и [Zydis](https://github.com/zyantific/zydis)
- Croteam и Timelock Studio за Serious Sam: Siberian Mayhem
- Главный инженер: ChatGPT (OpenAI)
