# Лаба 1 (модуль 2) - распределение коммитов

Здесь лежит готовая реализация первой лабораторной работы по 2 модулю (TCP-сервер и клиент на C++17 с POSIX-сокетами, без сторонних библиотек) и план того, как разбить файлы между тремя участниками для чистового репозитория.

При переносе проекта в итоговый репозиторий переименуйте `SUBMISSION_README.md` в `README.md`, чтобы там осталась только документация по самой программе без внутренней раскладки по коммитам.

## Быстрая проверка

```bash
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Запуск вручную в разных терминалах:

```bash
./build/server --host 127.0.0.1 --port 8080 --trace-states
./build/client --host 127.0.0.1 --port 8080 --ping --trace-states
./build/client --host 127.0.0.1 --port 8080 --nick Daniil
```

## Кто за какие файлы отвечает

Команда: Даниил Егоров, Егор Глазов, Максим Жулин. Модули поделены так, чтобы каждый заливал свою часть кода вместе с тестами на нее.

Даниил Егоров берет сборку, сетевые обертки над POSIX-сокетами, текстовый протокол, общие типы конечных автоматов и итоговый README:
- `.gitignore`
- `CMakeLists.txt` (базовая конфигурация, далее дописывается по мере появления целей)
- `include/common/socket_utils.hpp`, `src/common/socket_utils.cpp`
- `include/common/protocol.hpp`, `src/common/protocol.cpp`
- `include/common/state_machine.hpp`, `src/common/state_machine.cpp`
- `tests/test_protocol.cpp`
- `SUBMISSION_README.md` (в чистовой репозиторий кладется как `README.md`)

Егор Глазов делает хранилище истории сообщений (включая запись/чтение файла) и многоклиентский сервер на `poll()`:
- `include/server/chat_history.hpp`, `src/server/chat_history.cpp`
- `include/server/server.hpp`, `src/server/server.cpp`
- `src/server/main.cpp`
- `tests/test_history.cpp`

Максим Жулин делает клиента с режимами `ping` и интерактивного чата, обработкой таймаутов и интеграционные тесты клиент-сервер:
- `include/client/client.hpp`, `src/client/client.cpp`
- `src/client/main.cpp`
- `tests/test_integration.cpp`

## Порядок коммитов во второй репозиторий

Последовательность проверена на пошаговую сборку: после каждого коммита проект компилируется с `-Wall -Wextra -Wpedantic`, а доступные на этом этапе тесты проходят через `ctest`.

1. Даниил Егоров - `.gitignore`, `include/common/socket_utils.hpp`, `src/common/socket_utils.cpp`, `include/common/state_machine.hpp`, `src/common/state_machine.cpp` и начальный `CMakeLists.txt` (стандарт C++17, `Threads`, флаги предупреждений и цель `common_lib` из `socket_utils.cpp` и `state_machine.cpp`).
   Сообщение коммита: `feat(common): add CMake setup, POSIX socket utilities and FSM states`

2. Даниил Егоров - `include/common/protocol.hpp`, `src/common/protocol.cpp`, `tests/test_protocol.cpp`. В `CMakeLists.txt` добавляется `src/common/protocol.cpp` в `common_lib`, включается `enable_testing()` и цель `test_protocol` (`ProtocolTests`). После этого шага `ctest` гоняет `ProtocolTests`.
   Сообщение коммита: `feat(protocol): implement framed chat/ping protocol and unit tests`

3. Егор Глазов - `include/server/chat_history.hpp`, `src/server/chat_history.cpp`, `tests/test_history.cpp`. В `CMakeLists.txt` появляется `server_lib` (пока с `chat_history.cpp`) и цель `test_history` (`HistoryTests`). На этом этапе проходят `ProtocolTests` и `HistoryTests`.
   Сообщение коммита: `feat(history): implement chat history storage with file persistence and tests`

4. Егор Глазов - `include/server/server.hpp`, `src/server/server.cpp`, `src/server/main.cpp`. В `CMakeLists.txt` в `server_lib` дописывается `src/server/server.cpp` и добавляется бинарник `server`. Собирается `server`, проходят текущие тесты.
   Сообщение коммита: `feat(server): implement poll-based TCP server and state machine`

5. Максим Жулин - `include/client/client.hpp`, `src/client/client.cpp`, `src/client/main.cpp`. В `CMakeLists.txt` добавляются `client_lib` и бинарник `client`. После этого собираются и `server`, и `client`.
   Сообщение коммита: `feat(client): implement TCP client state machine, ping mode and interactive chat`

6. Максим Жулин - `tests/test_integration.cpp` и цель `test_integration` (`IntegrationTests`) в `CMakeLists.txt`. На этом шаге `CMakeLists.txt` уже полностью совпадает с итоговым, и `ctest` запускает все 3 набора тестов (`ProtocolTests`, `HistoryTests`, `IntegrationTests`).
   Сообщение коммита: `test(integration): add end-to-end TCP ping/pong, chat, history and error tests`

7. Даниил Егоров - перенос `SUBMISSION_README.md` как `README.md`.
   Сообщение коммита: `docs: add build, usage and architecture README`

## Таблица по файлам

| Файл | Автор | За что отвечает |
| :--- | :--- | :--- |
| `.gitignore` | Даниил Егоров | игнор папки сборки и логов |
| `CMakeLists.txt` | Даниил Егоров | цели сборки и CTest |
| `include/common/socket_utils.hpp`, `src/common/socket_utils.cpp` | Даниил Егоров | RAII-обертка `SocketFd` и работа с неблокирующими сокетами |
| `include/common/protocol.hpp`, `src/common/protocol.cpp` | Даниил Егоров | фрейминг, экранирование, парсинг и сериализация команд |
| `include/common/state_machine.hpp`, `src/common/state_machine.cpp` | Даниил Егоров | перечисления состояний FSM и трассировка переходов |
| `tests/test_protocol.cpp` | Даниил Егоров | юнит-тесты протокола и валидации кадров |
| `README.md` (из `SUBMISSION_README.md`) | Даниил Егоров | документация для сдаваемого репозитория |
| `include/server/chat_history.hpp`, `src/server/chat_history.cpp` | Егор Глазов | история чата в памяти и на диске |
| `include/server/server.hpp`, `src/server/server.cpp` | Егор Глазов | сервер на `poll()` и серверный автомат |
| `src/server/main.cpp` | Егор Глазов | точка входа и разбор флагов сервера |
| `tests/test_history.cpp` | Егор Глазов | юнит-тесты хранилища истории |
| `include/client/client.hpp`, `src/client/client.cpp` | Максим Жулин | клиент, клиентский автомат и команды чата |
| `src/client/main.cpp` | Максим Жулин | точка входа клиента и флаги `--ping` / `--ping-count` |
| `tests/test_integration.cpp` | Максим Жулин | интеграционные TCP-тесты и проверка ошибок |
