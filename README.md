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
   - Файлы: `.gitignore`, `CMakeLists.txt` (на первом шаге можно временно закомментировать цели `server`/`client`/`test_history`/`test_integration`, либо добавить их сразу после мержа Егора и Максима — проще всего добавить в коммит только `common_lib` + `test_protocol` или сделать отдельные ветки от базового каркаса), `include/common/socket_utils.hpp`, `src/common/socket_utils.cpp`, `include/common/state_machine.hpp`, `src/common/state_machine.cpp`.
   - Сообщение: `feat(common): add CMake setup, POSIX socket utilities and FSM states`
2. **Коммит 2 (Даниил Егоров):**
   - Файлы: `include/common/protocol.hpp`, `src/common/protocol.cpp`, `tests/test_protocol.cpp`
   - Сообщение: `feat(protocol): implement framed chat/ping protocol and unit tests`

### Этап 2 — Сервер и история переписки (Егор Глазов)
3. **Коммит 3 (Егор Глазов):**
   - Файлы: `include/server/chat_history.hpp`, `src/server/chat_history.cpp`, `tests/test_history.cpp`
   - Сообщение: `feat(history): implement chat history storage with file persistence and tests`
4. **Коммит 4 (Егор Глазов):**
   - Файлы: `include/server/server.hpp`, `src/server/server.cpp`, `src/server/main.cpp` (и подключение `server_lib`, `server`, `test_history` в `CMakeLists.txt`, если не было добавлено на этапе 1)
   - Сообщение: `feat(server): implement poll-based TCP server and state machine`

### Этап 3 — Клиент и сквозные тесты (Максим Жулин)
5. **Коммит 5 (Максим Жулин):**
   - Файлы: `include/client/client.hpp`, `src/client/client.cpp`, `src/client/main.cpp`
   - Сообщение: `feat(client): implement TCP client state machine, ping mode and interactive chat`
6. **Коммит 6 (Максим Жулин):**
   - Файлы: `tests/test_integration.cpp` (и подключение `client_lib`, `client`, `test_integration` в `CMakeLists.txt`, если не было добавлено на этапе 1)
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
