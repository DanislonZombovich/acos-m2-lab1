# Лаба 1, модуль 2: распределение по частям

Здесь лежит готовый вариант первой лабораторной по 2 модулю (TCP-сервер и клиент на C++17 поверх POSIX-сокетов, без сторонних зависимостей). Ниже проект разбит на 3 полностью независимые части для Даниила Егорова, Егора Глазова и Максима Жулина, чтобы каждый мог залить свой набор файлов одним коммитом или отдельной веткой без конфликтов в общих файлах.

Для чистового репозитория файл `SUBMISSION_README.md` нужно положить туда как `README.md` (а сам `SUBMISSION_README.md` и этот файл не переносить).

## Сборка и запуск

```bash
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Если хочется проверить вручную в разных терминалах:

```bash
./build/server --host 127.0.0.1 --port 8080 --trace-states
./build/client --host 127.0.0.1 --port 8080 --ping --trace-states
./build/client --host 127.0.0.1 --port 8080 --nick Daniil
```

## Распределение на 3 независимые части

Все 20 файлов чистового репозитория разделены так, чтобы ни один файл не повторялся у разных участников. Каждый берет только свою часть, делает одну ветку и один коммит (например, через pull request в `main`). Пересечений и конфликтов при слиянии не будет, потому что `CMakeLists.txt` и документация сразу целиком лежат в первой части.

Итоговая сборка и прогон `ctest` выполняются после того, как все 3 части попадут в общую ветку (по отдельности `CMakeLists.txt` уже ссылается на все исходники сервера, клиента и тестов).

### Часть 1. Даниил Егоров: сборка, общий слой (сокеты, протокол, FSM), юнит-тесты протокола и README

Файлы (10 шт.):
- `.gitignore`
- `CMakeLists.txt`
- `README.md` (взять содержимое из `SUBMISSION_README.md`)
- `include/common/socket_utils.hpp`
- `src/common/socket_utils.cpp`
- `include/common/protocol.hpp`
- `src/common/protocol.cpp`
- `include/common/state_machine.hpp`
- `src/common/state_machine.cpp`
- `tests/test_protocol.cpp`

Пример ветки и коммита:
- ветка: `feat/common-build-protocol`
- коммит: `feat(common): add CMake setup, common layer, protocol tests and README`

### Часть 2. Егор Глазов: история чата, многоклиентский сервер и юнит-тесты истории

Файлы (6 шт.):
- `include/server/chat_history.hpp`
- `src/server/chat_history.cpp`
- `include/server/server.hpp`
- `src/server/server.cpp`
- `src/server/main.cpp`
- `tests/test_history.cpp`

Пример ветки и коммита:
- ветка: `feat/server-history`
- коммит: `feat(server): implement chat history, poll-based TCP server and history tests`

### Часть 3. Максим Жулин: TCP-клиент, интерактивный режим и интеграционные тесты

Файлы (4 шт.):
- `include/client/client.hpp`
- `src/client/client.cpp`
- `src/client/main.cpp`
- `tests/test_integration.cpp`

Пример ветки и коммита:
- ветка: `feat/client-integration`
- коммит: `feat(client): implement TCP client, interactive mode and integration tests`
