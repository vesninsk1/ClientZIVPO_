cmake_minimum_required(VERSION 3.20)
project(ClientZIVPOService LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(ClientZIVPOService
    service.cpp
)

# Для служб Windows - НЕ WIN32_EXECUTABLE!
# Должна быть консольная подсистема, иначе SCM не может запустить
set_target_properties(ClientZIVPOService PROPERTIES
    WIN32_EXECUTABLE OFF
)

target_compile_definitions(ClientZIVPOService PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CONSOLE
)

target_link_libraries(ClientZIVPOService PRIVATE
    advapi32
    wtsapi32
    userenv
    rpcrt4
)