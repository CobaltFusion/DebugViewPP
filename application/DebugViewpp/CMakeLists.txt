project(Debugviewpp)

# Copier CHANGELOG.md/CHANGELOG.en.md dans res/ pour intégration comme ressources RCDATA
configure_file(
    ${CMAKE_SOURCE_DIR}/CHANGELOG.md
    ${CMAKE_CURRENT_SOURCE_DIR}/res/CHANGELOG.md
    COPYONLY
)
configure_file(
    ${CMAKE_SOURCE_DIR}/CHANGELOG.en.md
    ${CMAKE_CURRENT_SOURCE_DIR}/res/CHANGELOG.en.md
    COPYONLY
)

add_executable(Debugviewpp
    AboutDlg.cpp
    WhatsNewDlg.cpp
    IconSetNameDlg.cpp
    CLogViewTabItem2.cpp
    DebugView++.cpp
    DropTargetSupport.cpp
    FilterBar.cpp
    FilterDlg.cpp
    FilterPage.cpp
    FindDlg.cpp
    Grid.cpp
    HistoryDlg.cpp
    LogView.cpp
    MainFrame.cpp
    RegExDlg.cpp
    RenameProcessDlg.cpp
    RunDlg.cpp
    SourceDlg.cpp
    SourcesDlg.cpp
    ThemeState.cpp
    DarkModeCompatibility.cpp
    DarkDialogClassify.cpp
    DarkDialogCore.cpp
    DarkMessageBox.cpp
    FileDialogFilter.cpp
    ThemeManager.cpp
    DebugView++.rc
    DebugView++.manifest
 )

target_link_libraries(Debugviewpp
PRIVATE
    project::definitions
    project::compile_features
    project::compile_options
    project::gui_link_options
    nuget::wtl
    dv::cobaltfusion
    dv::tabbingframework
    dv::propertygrid
    dv::indexedstorage
    dv::library
    dv::win32
    dwmapi
    uxtheme
)

install(TARGETS Debugviewpp DESTINATION bin)

# Optional application icon (not embedded, see ToolbarIconNames.h kApplicationIconName): copied next to the exe when the file exists,
# the application falls back to its embedded icon otherwise. Decided when CMake configures: re-run it after adding or removing the file.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/res/IDR_MAINFRAME.ico)
  add_custom_command(
    TARGET Debugviewpp
    POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:Debugviewpp>/res
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_CURRENT_SOURCE_DIR}/res/IDR_MAINFRAME.ico
            $<TARGET_FILE_DIR:Debugviewpp>/res/IDR_MAINFRAME.ico
  )
  install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/res/IDR_MAINFRAME.ico DESTINATION bin/res)
endif()

# Icon sets shipped with the application (res/iconsets/<set name>/{dark,light}/*.ico): copied into the res folder next to the exe.
# The one named kShippedIconSet in MainFrame.cpp is the active one until the user chooses another.
if(IS_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/res/iconsets)
  add_custom_command(
    TARGET Debugviewpp
    POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/res/iconsets
            $<TARGET_FILE_DIR:Debugviewpp>/res
  )
  install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/res/iconsets/ DESTINATION bin/res)
endif()

target_include_directories(Debugviewpp PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../include>
)

set(DEBUGVIEWPP_RESTART_FLAG "${CMAKE_BINARY_DIR}/debugviewpp_restart.flag")

# Use add_custom_target (not PRE_BUILD) so MSBuild ALWAYS runs the kill step,
# even on incremental builds where no source files changed.
add_custom_target(kill_debugviewpp ALL
    COMMAND ${CMAKE_COMMAND}
            -DPROCESS_NAME=Debugviewpp.exe
            -DFLAG_FILE=${DEBUGVIEWPP_RESTART_FLAG}
            -P ${CMAKE_SOURCE_DIR}/cmake/kill_process.cmake
    COMMAND ${CMAKE_COMMAND}
            -DPROCESS_NAME=Debugviewpp-small.exe
            -DFLAG_FILE=${DEBUGVIEWPP_RESTART_FLAG}
            -P ${CMAKE_SOURCE_DIR}/cmake/kill_process.cmake
    COMMENT "Kill running Debugviewpp*.exe before build"
)
add_dependencies(Debugviewpp kill_debugviewpp)

add_custom_command(
  TARGET Debugviewpp
  POST_BUILD
  # Single non-fatal script: copy + UPX (handles locked files gracefully)
  COMMAND ${CMAKE_COMMAND}
          -DSOURCE_EXE=$<TARGET_FILE:Debugviewpp>
          -DTARGET_SMALL=${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/Debugviewpp-small.exe
          -DUPX_EXECUTABLE=${PROJECT_UTILS_DIRECTORY}/upx.exe
          -P ${CMAKE_SOURCE_DIR}/cmake/postbuild.cmake
)

install(FILES $<TARGET_FILE_DIR:Debugviewpp>/Debugviewpp-small.exe DESTINATION bin)
