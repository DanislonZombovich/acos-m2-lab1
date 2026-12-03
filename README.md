# Лабораторная работа №1 (модуль 2) — Распределение работы в команде

Репозиторий содержит готовое решение лабораторной работы №1 (модуль 2): клиент-серверное приложение на C++17 (только `std` и POSIX TCP-сокеты) с конечными автоматами, обменом `ping`/`pong`, многоклиентским чатом с историей переписки, обработкой ошибок, сборкой через CMake и автотестами CTest.

> Важно: при переносе проекта в **итоговый (чистовой) репозиторий** используйте файл [`SUBMISSION_README.md`](SUBMISSION_README.md) в качестве основного `README.md` (переименуйте его в `README.md`), чтобы в сдаваемом репозитории была только проектная документация без таблицы распределения коммитов.

---

## Быстрая проверка проекта

```bash
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Запуск сервера и клиента:

```bash
./build/server --host 127.0.0.1 --port 8080 --trace-states
./build/client --host 127.0.0.1 --port 8080 --ping --trace-states
./build/client --host 127.0.0.1 --port 8080 --nick Daniil
```

---

## Распределение файлов по участникам (для второго репозитория)

Команда: **Даниил Егоров**, **Егор Глазов**, **Максим Жулин**.

Зоны ответственности разделены по независимым модулям проекта так, чтобы каждый участник коммитил свой логически законченный слой кода и тесты к нему.

### 1. Даниил Егоров — сборка, сетевой слой, протокол, FSM и документация

Отвечает за базовую инфраструктуру проекта, RAII-обёртку над POSIX-сокетами, парсер/сериализатор текстового протокола, описание состояний конечных автоматов и документацию.

**Файлы:**
- `.gitignore`
- `CMakeLists.txt` *(можно сначала добавить каркас с `common_lib` и `test_protocol`, либо сразу полный `CMakeLists.txt` — см. порядок коммитов ниже)*
- `include/common/socket_utils.hpp`
- `src/common/socket_utils.cpp`
- `include/common/protocol.hpp`
- `src/common/protocol.cpp`
- `include/common/state_machine.hpp`
- `src/common/state_machine.cpp`
- `tests/test_protocol.cpp`
- `SUBMISSION_README.md` → в чистовом репо положить как `README.md`

### 2. Егор Глазов — история переписки и многоклиентский TCP-сервер

Отвечает за хранение и файловую персистентность истории сообщений, обработку клиентских сессий на `poll()`, серверную машину состояний (`WaitRequest` → `ProcessRequest` → `SendResponse` / `ErrorHandling`) и тесты хранилища.

**Файлы:**
- `include/server/chat_history.hpp`
- `src/server/chat_history.cpp`
- `include/server/server.hpp`
- `src/server/server.cpp`
- `src/server/main.cpp`
- `tests/test_history.cpp`

### 3. Максим Жулин — TCP-клиент, интерактивный чат, CLI и интеграционные тесты

Отвечает за клиентскую машину состояний (`CreateRequest` → `WaitResponse` → `ReadResponse` / `ErrorHandling`), интерактивный режим чата, режим `ping`/`pong`, обработку таймаутов и сквозное клиент-серверное тестирование.

**Файлы:**
- `include/client/client.hpp`
- `src/client/client.cpp`
- `src/client/main.cpp`
- `tests/test_integration.cpp`

---

## Рекомендуемый порядок коммитов во второй репозиторий

Чтобы история коммитов выглядела естественно и сборка проходила на каждом этапе (или в ветках с последующим merge/PR):

### Этап 1 — Инициализация и базовый слой (Даниил Егоров)
1. **Коммит 1 (Даниил Егоров):**
   - Файлы: `.gitignore`, `include/common/socket_utils.hpp`, `src/common/socket_utils.cpp`, `include/common/state_machine.hpp`, `src/common/state_machine.cpp`, и начальный `CMakeLists.txt` (только `cmake_minimum_required`, `project`, стандарт C++17, `Threads`, `-Wall -Wextra -Wpedantic` и цель `common_lib` с `socket_utils.cpp` и `state_machine.cpp`).
   - Сообщение: `feat(common): add CMake setup, POSIX socket utilities and FSM states`
2. **Коммит 2 (Даниил Егоров):**
   - Файлы: `include/common/protocol.hpp`, `src/common/protocol.cpp`, `tests/test_protocol.cpp` + добавление `src/common/protocol.cpp` в `common_lib`, `enable_testing()` и цели `test_protocol` (`ProtocolTests`) в `CMakeLists.txt`.
   - Проверка на этом шаге: `cmake -S . -B build && cmake --build build && ctest --test-dir build --output-on-failure` (проходит `ProtocolTests`).
   - Сообщение: `feat(protocol): implement framed chat/ping protocol and unit tests`

### Этап 2 — Сервер и история переписки (Егор Глазов)
3. **Коммит 3 (Егор Глазов):**
   - Файлы: `include/server/chat_history.hpp`, `src/server/chat_history.cpp`, `tests/test_history.cpp` + добавление `server_lib` (пока только с `src/server/chat_history.cpp`) и цели `test_history` (`HistoryTests`) в `CMakeLists.txt`.
   - Проверка на этом шаге: `cmake --build build && ctest --test-dir build --output-on-failure` (проходят `ProtocolTests` и `HistoryTests`).
   - Сообщение: `feat(history): implement chat history storage with file persistence and tests`
4. **Коммит 4 (Егор Глазов):**
   - Файлы: `include/server/server.hpp`, `src/server/server.cpp`, `src/server/main.cpp` + добавление `src/server/server.cpp` в `server_lib` и исполняемой цели `server` в `CMakeLists.txt`.
   - Проверка на этом шаге: `cmake --build build` (собирается `server` и проходят все текущие тесты).
   - Сообщение: `feat(server): implement poll-based TCP server and state machine`

### Этап 3 — Клиент и сквозные тесты (Максим Жулин)
5. **Коммит 5 (Максим Жулин):**
   - Файлы: `include/client/client.hpp`, `src/client/client.cpp`, `src/client/main.cpp` + добавление `client_lib` и исполняемой цели `client` в `CMakeLists.txt`.
   - Проверка на этом шаге: `cmake --build build` (собираются оба приложения `server` и `client`).
   - Сообщение: `feat(client): implement TCP client state machine, ping mode and interactive chat`
6. **Коммит 6 (Максим Жулин):**
   - Файлы: `tests/test_integration.cpp` + добавление цели `test_integration` (`IntegrationTests`) в `CMakeLists.txt` (после этого шага `CMakeLists.txt` полностью совпадает с итоговым).
   - Проверка на этом шаге: `cmake --build build && ctest --test-dir build --output-on-failure` (проходят все 3 набора: `ProtocolTests`, `HistoryTests`, `IntegrationTests`).
   - Сообщение: `test(integration): add end-to-end TCP ping/pong, chat, history and error tests`

### Этап 4 — Итоговая документация (Даниил Егоров)
7. **Коммит 7 (Даниил Егоров):**
   - Файлы: `README.md` (содержимое из `SUBMISSION_README.md`)
   - Сообщение: `docs: add build, usage and architecture README`

---

## Сводная таблица по файлам

| Файл | Ответственный | Назначение |
| :--- | :--- | :--- |
| `.gitignore` | Даниил Егоров | Исключение артефактов сборки и логов |
| `CMakeLists.txt` | Даниил Егоров | Конфигурация CMake и CTest |
| `include/common/socket_utils.hpp`, `src/common/socket_utils.cpp` | Даниил Егоров | RAII `SocketFd`, неблокирующие TCP-утилиты |
| `include/common/protocol.hpp`, `src/common/protocol.cpp` | Даниил Егоров | Фрейминг, экранирование, парсинг и сериализация команд |
| `include/common/state_machine.hpp`, `src/common/state_machine.cpp` | Даниил Егоров | Состояния и трассировщик переходов FSM |
| `tests/test_protocol.cpp` | Даниил Егоров | Юнит-тесты протокола, фрейминга и валидации |
| `README.md` (из `SUBMISSION_README.md`) | Даниил Егоров | Документация проекта |
| `include/server/chat_history.hpp`, `src/server/chat_history.cpp` | Егор Глазов | Хранение и файловая персистентность истории |
| `include/server/server.hpp`, `src/server/server.cpp` | Егор Глазов | Многоклиентский TCP-сервер и серверная FSM |
| `src/server/main.cpp` | Егор Глазов | CLI и запуск сервера |
| `tests/test_history.cpp` | Егор Глазов | Юнит-тесты истории чата |
| `include/client/client.hpp`, `src/client/client.cpp` | Максим Жулин | TCP-клиент, клиентская FSM, интерактивный чат |
| `src/client/main.cpp` | Максим Жулин | CLI и режим `--ping` / `--ping-count` |
| `tests/test_integration.cpp` | Максим Жулин | Интеграционные TCP-тесты и проверка ошибок |
