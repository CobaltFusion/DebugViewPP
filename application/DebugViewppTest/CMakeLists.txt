project(DebugviewppTest)

add_executable(${PROJECT_NAME}
    DebugView++Test.cpp
    DarkDialogTest.cpp
    FileDialogFilterTest.cpp
    ../DebugViewpp/ThemeState.cpp
    ../DebugViewpp/DarkDialogClassify.cpp
    ../DebugViewpp/FileDialogFilter.cpp
)

target_link_libraries(${PROJECT_NAME}
PRIVATE
    project::definitions
    project::compile_features
    project::compile_options
    GTest::gtest_main
    dv::library
    dv::indexedstorage
    CobaltFusion
    LibArchive::LibArchive
    nuget::wtl
)

target_compile_definitions(${PROJECT_NAME} PRIVATE LIBARCHIVE_STATIC)

target_include_directories(${PROJECT_NAME} PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../include>
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../DebugViewpp>
)

# the files the tests read, see testdata/README.md
target_compile_definitions(${PROJECT_NAME} PRIVATE TESTDATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/testdata")

# the resource file whose menus the icon name table must cover (drift test)
target_compile_definitions(${PROJECT_NAME} PRIVATE DEBUGVIEWPP_RC="${CMAKE_CURRENT_SOURCE_DIR}/../DebugViewpp/DebugView++.rc")

add_test(${PROJECT_NAME} "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/${PROJECT_NAME}" WORKING_DIRECTORY ${CMAKE_RUNTIME_OUTPUT_DIRECTORY})
