lvui_generate(NAME NativeHomeLanding SOURCE App/Dreamscapes/Views/Home/NativeHomeLanding.lvui
    FRAMEWORK iiGUI INCLUDES Dreamscapes/Views/Home/NativeHomeLandingView.h OUTPUT_VARIABLE _native_home_landing)
lvui_generate(NAME NativeHomeWorkspace SOURCE App/Dreamscapes/Views/Home/NativeHomeWorkspace.lvui
    FRAMEWORK iiGUI INCLUDES Dreamscapes/Views/Home/NativeHomeWorkspaceView.h OUTPUT_VARIABLE _native_home_workspace)
add_library(DreamscapesHomeWorkspaceNative STATIC
    App/Dreamscapes/Views/Home/NativeHomeWorkspace.h App/Dreamscapes/Views/Home/NativeHomeWorkspace.cpp
    App/Dreamscapes/Views/Home/NativeHomeLanding.h App/Dreamscapes/Views/Home/NativeHomeLanding.cpp
    App/Dreamscapes/Views/Home/NativeHomeLandingView.h App/Dreamscapes/Views/Home/NativeHomeLandingView.cpp "${_native_home_landing}"
    App/Dreamscapes/Views/Home/NativeHomeWorkspaceView.h App/Dreamscapes/Views/Home/NativeHomeWorkspaceView.cpp
    App/Dreamscapes/Views/Home/NativeHomeWorkspacePair.h App/Dreamscapes/Views/Home/NativeHomeWorkspacePair.cpp
    App/Dreamscapes/Views/Home/NativeHomeComposerWorkspaceBinding.h App/Dreamscapes/Views/Home/NativeHomeComposerWorkspaceBinding.cpp
    App/Dreamscapes/Views/Home/NativeHomeWorkspaceSources.h App/Dreamscapes/Views/Home/NativeHomeWorkspaceSources.cpp "${_native_home_workspace}")
set_target_properties(DreamscapesHomeWorkspaceNative PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_compile_features(DreamscapesHomeWorkspaceNative PUBLIC cxx_std_23)
target_include_directories(DreamscapesHomeWorkspaceNative PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/App" PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(DreamscapesHomeWorkspaceNative PUBLIC DreamscapesHomeSidebarNative DreamscapesHomeQueueNative
    DreamscapesHomeRecentFilesNative DreamscapesHomeSelectedFileNative DreamscapesHomeRecentGenerationsNative DreamscapesHomeComposerNative LVUI::Native iiGUI::iiGUI)
if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING)
    add_executable(DreamscapesNativeHomeWorkspaceTests tests/tst_native_home_workspace.cpp)
    set_target_properties(DreamscapesNativeHomeWorkspaceTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(DreamscapesNativeHomeWorkspaceTests PRIVATE DreamscapesHomeWorkspaceNative)
    add_test(NAME Dreamscapes.NativeHomeWorkspace COMMAND DreamscapesNativeHomeWorkspaceTests)
    add_executable(DreamscapesNativeHomeComposerWorkspaceBindingTests tests/tst_native_home_composer_workspace_binding.cpp)
    set_target_properties(DreamscapesNativeHomeComposerWorkspaceBindingTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(DreamscapesNativeHomeComposerWorkspaceBindingTests PRIVATE DreamscapesHomeWorkspaceNative DreamscapesHomeComposerNative)
    add_test(NAME Dreamscapes.NativeHomeComposerWorkspaceBinding COMMAND DreamscapesNativeHomeComposerWorkspaceBindingTests)
    if(DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR AND EXISTS "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}/iiGUI/WidgetState.h")
        add_executable(DreamscapesNativeHomeWorkspaceWidgetTests tests/tst_native_home_workspace_widget.cpp)
        set_target_properties(DreamscapesNativeHomeWorkspaceWidgetTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
        target_include_directories(DreamscapesNativeHomeWorkspaceWidgetTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeHomeWorkspaceWidgetTests PRIVATE DreamscapesHomeWorkspaceNative)
        add_test(NAME Dreamscapes.NativeHomeWorkspaceWidget COMMAND DreamscapesNativeHomeWorkspaceWidgetTests
            "${CMAKE_CURRENT_SOURCE_DIR}/resources/design/Home/queue-ready.svg")
        add_executable(DreamscapesNativeHomeWorkspaceComposerWidgetTests tests/tst_native_home_workspace_composer_widget.cpp)
        set_target_properties(DreamscapesNativeHomeWorkspaceComposerWidgetTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
        target_include_directories(DreamscapesNativeHomeWorkspaceComposerWidgetTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeHomeWorkspaceComposerWidgetTests PRIVATE DreamscapesHomeWorkspaceNative)
        add_test(NAME Dreamscapes.NativeHomeWorkspaceComposerWidget COMMAND DreamscapesNativeHomeWorkspaceComposerWidgetTests
            "${CMAKE_CURRENT_SOURCE_DIR}/resources/design/Home/queue-ready.svg")
        find_package(Python3 REQUIRED COMPONENTS Interpreter)
        add_test(NAME Dreamscapes.NativeHomeWorkspaceRendererBoundary
            COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_review_renderer_boundary.py"
                "${_native_home_workspace}" "$<TARGET_FILE:DreamscapesNativeHomeWorkspaceWidgetTests>" native-view)
    endif()
endif()
