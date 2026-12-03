cmake_minimum_required(VERSION 3.16)
project(acos_m2_lab1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

add_compile_options(-Wall -Wextra -Wpedantic)

add_library(common_lib STATIC
    src/common/socket_utils.cpp
    src/common/protocol.cpp
    src/common/state_machine.cpp
)
target_include_directories(common_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

add_library(server_lib STATIC
    src/server/chat_history.cpp
    src/server/server.cpp
)
target_link_libraries(server_lib PUBLIC common_lib)

add_library(client_lib STATIC
    src/client/client.cpp
)
target_link_libraries(client_lib PUBLIC common_lib)

add_executable(server src/server/main.cpp)
target_link_libraries(server PRIVATE server_lib)

add_executable(client src/client/main.cpp)
target_link_libraries(client PRIVATE client_lib)

enable_testing()

add_executable(test_protocol tests/test_protocol.cpp)
target_link_libraries(test_protocol PRIVATE common_lib)
add_test(NAME ProtocolTests COMMAND test_protocol)

add_executable(test_history tests/test_history.cpp)
target_link_libraries(test_history PRIVATE server_lib)
add_test(NAME HistoryTests COMMAND test_history)

add_executable(test_integration tests/test_integration.cpp)
target_link_libraries(test_integration PRIVATE server_lib client_lib Threads::Threads)
add_test(NAME IntegrationTests COMMAND test_integration)
