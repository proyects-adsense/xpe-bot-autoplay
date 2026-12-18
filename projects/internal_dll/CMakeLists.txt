cmake_minimum_required(VERSION 3.24)
project(xpe_internal LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(xpe_internal SHARED
    src/dllmain.cpp
    src/runtime.cpp
    src/entity_reader.cpp
    src/schema_cache.cpp
    src/schema_resolver.cpp
    src/combat_types.cpp
    src/combo_engine.cpp
    src/mobility_engine.cpp
    src/offstage_engine.cpp
    src/counter_engine.cpp
    src/combat_engine.cpp
    src/decision_engine.cpp
    src/prediction_engine.cpp
    src/input_guard.cpp
    src/input_emitter.cpp
    src/diagnostics.cpp
    src/config_store.cpp
    src/ui_model.cpp
    src/neon_panel.cpp
    resources/internal_dll.rc
)

target_include_directories(xpe_internal PRIVATE
    include
    data
)
target_compile_definitions(xpe_internal PRIVATE
    WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE XPE_INTERNAL_BUILD)
target_compile_options(xpe_internal PRIVATE /EHsc /W4 /permissive-)
target_link_libraries(xpe_internal PRIVATE user32 gdi32)

set_target_properties(xpe_internal PROPERTIES
    OUTPUT_NAME "xpe_internal"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
