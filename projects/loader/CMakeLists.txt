cmake_minimum_required(VERSION 3.24)

project(xpe_loader LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(xpe_loader WIN32
    src/main.cpp
    src/loader_panel.cpp
    src/rpc.cpp
    resources/loader.rc
)

target_include_directories(xpe_loader PRIVATE include)

target_compile_definitions(xpe_loader PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
)

target_link_libraries(xpe_loader PRIVATE
    user32
    advapi32
    psapi
    shell32
)

if (MSVC)
    target_link_options(xpe_loader PRIVATE "/MANIFEST:NO")
endif()

set_target_properties(xpe_loader PROPERTIES
    OUTPUT_NAME "xpe_loader"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
