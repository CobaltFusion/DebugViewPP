project(DebugviewppTest)

add_executable(${PROJECT_NAME}
    DebugView++Test.cpp
    ../DebugViewpp/ThemeState.cpp
)

target_link_libraries(${PROJECT_NAME}
PRIVATE
    project::definitions
    project::compile_features
    project::compile_options
    nuget::boost_test
    dv::library
    dv::indexedstorage
    CobaltFusion
    LibArchive::LibArchive
)

target_compile_definitions(${PROJECT_NAME} PRIVATE LIBARCHIVE_STATIC)

target_include_directories(${PROJECT_NAME} PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../include>
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../DebugViewpp>
)

add_test(${PROJECT_NAME} "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/${PROJECT_NAME}" WORKING_DIRECTORY ${CMAKE_RUNTIME_OUTPUT_DIRECTORY})
