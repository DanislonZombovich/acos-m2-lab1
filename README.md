# Лаба 1, модуль 2: распределение коммитов

Здесь лежит готовый вариант первой лабораторной по 2 модулю (TCP-сервер и клиент на C++17 поверх POSIX-сокетов, без сторонних зависимостей). Помимо кода в репозитории расписано, как разложить файлы по коммитам во втором (чистовом) репозитории от лица трех участников: Даниила Егорова, Егора Глазова и Максима Жулина.

Для чистового репозитория берите `SUBMISSION_README.md` и кладите его туда как `README.md` (а сам `SUBMISSION_README.md` и этот файл не переносите).

## Сборка и запуск

```bash
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Если хочется потыкать руками в разных терминалах:

```bash
./build/server --host 127.0.0.1 --port 8080 --trace-states
./build/client --host 127.0.0.1 --port 8080 --ping --trace-states
./build/client --host 127.0.0.1 --port 8080 --nick Daniil
```

## Зоны ответственности

Работу поделили по слоям так, чтобы у каждого были свои исходники, заголовки и тесты:

- Даниил Егоров отвечает за сборку, обертки над сокетами, текстовый протокол, перечисления состояний FSM и итоговый README (`.gitignore`, `CMakeLists.txt`, `common/socket_utils.*`, `common/protocol.*`, `common/state_machine.*`, `tests/test_protocol.cpp`, `README.md` из `SUBMISSION_README.md`).
- Егор Глазов делает хранилище истории сообщений и многоклиентский сервер на `poll()` (`server/chat_history.*`, `server/server.*`, `src/server/main.cpp`, `tests/test_history.cpp`).
- Максим Жулин пишет клиента, интерактивный режим с командами и интеграционные тесты (`client/client.*`, `src/client/main.cpp`, `tests/test_integration.cpp`).

## Порядок коммитов во второй репозиторий

Каждый шаг ниже проверен пошаговой сборкой с флагами `-Wall -Wextra -Wpedantic`: после любого коммита из списка проект собирается без ошибок, а доступные на тот момент тесты проходят через `ctest`.

1. Даниил Егоров: добавляет `.gitignore`, `include/common/socket_utils.hpp`, `src/common/socket_utils.cpp`, `include/common/state_machine.hpp`, `src/common/state_machine.cpp` и стартовый `CMakeLists.txt` (C++17, `Threads`, флаги предупреждений, цель `common_lib` из `socket_utils.cpp` и `state_machine.cpp`).
   Коммит: `feat(common): add CMake setup, POSIX socket utilities and FSM states`

2. Даниил Егоров: кладет `include/common/protocol.hpp`, `src/common/protocol.cpp` и `tests/test_protocol.cpp`. В `CMakeLists.txt` дописывает `src/common/protocol.cpp` в `common_lib`, включает `enable_testing()` и регистрирует `test_protocol` (`ProtocolTests`).
   Коммит: `feat(protocol): implement framed chat/ping protocol and unit tests`

3. Егор Глазов: добавляет `include/server/chat_history.hpp`, `src/server/chat_history.cpp` и `tests/test_history.cpp`. В `CMakeLists.txt` появляется `server_lib` (пока только `chat_history.cpp`, линкуется с `common_lib`) и цель `test_history` (`HistoryTests`). На этом шаге проходят оба набора юнит-тестов.
   Коммит: `feat(history): implement chat history storage with file persistence and tests`

4. Егор Глазов: догружает `include/server/server.hpp`, `src/server/server.cpp` и `src/server/main.cpp`, добавляет `src/server/server.cpp` в `server_lib` и собирает бинарник `server`.
   Коммит: `feat(server): implement poll-based TCP server and state machine`

5. Максим Жулин: добавляет `include/client/client.hpp`, `src/client/client.cpp` и `src/client/main.cpp`, в `CMakeLists.txt` появляются `client_lib` и исполняемый файл `client`.
   Коммит: `feat(client): implement TCP client state machine, ping mode and interactive chat`

6. Максим Жулин: заливает `tests/test_integration.cpp` и цель `test_integration` (`IntegrationTests`) с `Threads::Threads` в `CMakeLists.txt`. После этого `CMakeLists.txt` полностью совпадает с текущим, а `ctest` прогоняет все три набора тестов (`ProtocolTests`, `HistoryTests`, `IntegrationTests`).
   Коммит: `test(integration): add end-to-end TCP ping/pong, chat, history and error tests`

7. Даниил Егоров: копирует содержимое `SUBMISSION_README.md` в `README.md` чистового репозитория (сам `SUBMISSION_README.md` добавлять не нужно).
   Коммит: `docs: add build, usage and architecture README`
