cmake_minimum_required(VERSION 3.16)

project(MiniIM LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
find_package(OpenSSL REQUIRED)

pkg_check_modules(MARIADB REQUIRED
    IMPORTED_TARGET libmariadb)

pkg_check_modules(HIREDIS REQUIRED
    IMPORTED_TARGET hiredis)

add_executable(server src/server.cpp)

target_include_directories(server PRIVATE include)

target_compile_options(server PRIVATE
    -Wall -Wextra
)

target_link_libraries(server PRIVATE
    PkgConfig::MARIADB
    PkgConfig::HIREDIS
    OpenSSL::Crypto
)
