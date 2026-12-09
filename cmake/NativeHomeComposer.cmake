lvui_generate(NAME NativeHomeComposerPrompt SOURCE App/Dreamscapes/Views/Home/NativeHomeComposerPrompt.lvui
    FRAMEWORK iiGUI INCLUDES Dreamscapes/Views/Home/NativeHomeComposerPromptView.h OUTPUT_VARIABLE _native_home_composer_prompt)
lvui_generate(NAME NativeHomeComposerChoice SOURCE App/Dreamscapes/Views/Home/NativeHomeComposerChoice.lvui
    FRAMEWORK iiGUI INCLUDES Dreamscapes/Views/Home/NativeHomeComposerChoiceView.h OUTPUT_VARIABLE _native_home_composer_choice)
lvui_generate(NAME NativeHomeComposerSeed SOURCE App/Dreamscapes/Views/Home/NativeHomeComposerSeed.lvui
    FRAMEWORK iiGUI INCLUDES Dreamscapes/Views/Home/NativeHomeComposerSeedView.h OUTPUT_VARIABLE _native_home_composer_seed)
lvui_generate(NAME NativeHomePresetSave SOURCE App/Dreamscapes/Views/Home/NativeHomePresetSave.lvui
    FRAMEWORK iiGUI INCLUDES Dreamscapes/Views/Home/NativeHomePresetSaveView.h OUTPUT_VARIABLE _native_home_preset_save)
lvui_generate(NAME NativeHomeAttachments SOURCE App/Dreamscapes/Views/Home/NativeHomeAttachments.lvui
    FRAMEWORK iiGUI INCLUDES Dreamscapes/Views/Home/NativeHomeAttachmentsView.h OUTPUT_VARIABLE _native_home_attachments)
lvui_generate(NAME NativeHomeComposerAction SOURCE App/Dreamscapes/Views/Home/NativeHomeComposerAction.lvui
    FRAMEWORK iiGUI INCLUDES Dreamscapes/Views/Home/NativeHomeComposerActionView.h OUTPUT_VARIABLE _native_home_composer_action)
lvui_generate(NAME NativeHomeNegativePrompt SOURCE App/Dreamscapes/Views/Home/NativeHomeNegativePrompt.lvui
    FRAMEWORK iiGUI INCLUDES Dreamscapes/Views/Home/NativeHomeNegativePromptView.h OUTPUT_VARIABLE _native_home_negative_prompt)
lvui_generate(NAME NativeHomeComposerPanel SOURCE App/Dreamscapes/Views/Home/NativeHomeComposerPanel.lvui
    FRAMEWORK iiGUI INCLUDES Dreamscapes/Views/Home/NativeHomeComposerPanelView.h OUTPUT_VARIABLE _native_home_composer_panel)
lvui_generate(NAME NativeHomePresetGroup SOURCE App/Dreamscapes/Views/Home/NativeHomePresetGroup.lvui
    FRAMEWORK iiGUI INCLUDES Dreamscapes/Views/Home/NativeHomePresetGroupView.h OUTPUT_VARIABLE _native_home_preset_group)
add_library(DreamscapesHomeComposerNative STATIC
    App/Dreamscapes/Views/Home/NativeHomeComposer.h App/Dreamscapes/Views/Home/NativeHomeComposer.cpp
    App/Dreamscapes/Views/Home/NativeHomeComposerPrompt.h App/Dreamscapes/Views/Home/NativeHomeComposerPrompt.cpp
    App/Dreamscapes/Views/Home/NativeHomeComposerChoice.h App/Dreamscapes/Views/Home/NativeHomeComposerChoice.cpp
    App/Dreamscapes/Views/Home/NativeHomeComposerSeed.h App/Dreamscapes/Views/Home/NativeHomeComposerSeed.cpp
    App/Dreamscapes/Views/Home/NativeHomePresetSave.h App/Dreamscapes/Views/Home/NativeHomePresetSave.cpp
    App/Dreamscapes/Views/Home/NativeHomeAttachments.h App/Dreamscapes/Views/Home/NativeHomeAttachments.cpp
    App/Dreamscapes/Views/Home/NativeHomeComposerAction.h App/Dreamscapes/Views/Home/NativeHomeComposerAction.cpp
    App/Dreamscapes/Views/Home/NativeHomeComposerLayout.h App/Dreamscapes/Views/Home/NativeHomeComposerLayout.cpp
    App/Dreamscapes/Views/Home/NativeHomeComposerPanel.h App/Dreamscapes/Views/Home/NativeHomeComposerPanel.cpp
    App/Dreamscapes/Views/Home/NativeHomeComposerPanelView.h App/Dreamscapes/Views/Home/NativeHomeComposerPanelView.cpp "${_native_home_composer_panel}"
    App/Dreamscapes/Views/Home/NativeHomeComposerGrid.h App/Dreamscapes/Views/Home/NativeHomeComposerGrid.cpp
    App/Dreamscapes/Views/Home/NativeHomeComposerSources.h App/Dreamscapes/Views/Home/NativeHomeComposerSources.cpp
    App/Dreamscapes/Views/Home/NativeHomeComposerFactory.h App/Dreamscapes/Views/Home/NativeHomeComposerFactory.cpp
    App/Dreamscapes/Views/Home/NativeHomePresetGroup.h App/Dreamscapes/Views/Home/NativeHomePresetGroup.cpp
    App/Dreamscapes/Views/Home/NativeHomePresetGroupView.h App/Dreamscapes/Views/Home/NativeHomePresetGroupView.cpp "${_native_home_preset_group}"
    App/Dreamscapes/Views/Home/NativeHomeNegativePrompt.h App/Dreamscapes/Views/Home/NativeHomeNegativePrompt.cpp
    App/Dreamscapes/Views/Home/NativeHomeNegativePromptView.h App/Dreamscapes/Views/Home/NativeHomeNegativePromptView.cpp "${_native_home_negative_prompt}"
    App/Dreamscapes/Views/Home/NativeHomeComposerActionView.h App/Dreamscapes/Views/Home/NativeHomeComposerActionView.cpp "${_native_home_composer_action}"
    App/Dreamscapes/Views/Home/NativeHomeAttachmentsView.h App/Dreamscapes/Views/Home/NativeHomeAttachmentsView.cpp "${_native_home_attachments}"
    App/Dreamscapes/Views/Home/NativeHomePresetSaveView.h App/Dreamscapes/Views/Home/NativeHomePresetSaveView.cpp "${_native_home_preset_save}"
    App/Dreamscapes/Views/Home/NativeHomeComposerSeedView.h App/Dreamscapes/Views/Home/NativeHomeComposerSeedView.cpp "${_native_home_composer_seed}"
    App/Dreamscapes/Views/Home/NativeHomeComposerPromptView.h App/Dreamscapes/Views/Home/NativeHomeComposerPromptView.cpp "${_native_home_composer_prompt}"
    App/Dreamscapes/Views/Home/NativeHomeComposerChoiceView.h App/Dreamscapes/Views/Home/NativeHomeComposerChoiceView.cpp "${_native_home_composer_choice}")
set_target_properties(DreamscapesHomeComposerNative PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_compile_features(DreamscapesHomeComposerNative PUBLIC cxx_std_23)
target_include_directories(DreamscapesHomeComposerNative PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/App" PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(DreamscapesHomeComposerNative PUBLIC DreamscapesViewModelsNative LVUI::Native iiGUI::iiGUI)
if(TARGET DreamscapesGeneration)
    add_library(DreamscapesHomeComposerSession STATIC
        App/Dreamscapes/Views/Home/NativeHomeComposerSession.h App/Dreamscapes/Views/Home/NativeHomeComposerSession.cpp
        App/Dreamscapes/Views/Home/NativeHomeReferenceBinding.h App/Dreamscapes/Views/Home/NativeHomeReferenceBinding.cpp
        App/Dreamscapes/Views/Home/NativeHomeReferencePicker.h App/Dreamscapes/Views/Home/NativeHomeReferencePicker.cpp)
    set_target_properties(DreamscapesHomeComposerSession PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_compile_features(DreamscapesHomeComposerSession PUBLIC cxx_std_23)
    target_link_libraries(DreamscapesHomeComposerSession PUBLIC DreamscapesHomeComposerNative DreamscapesGeneration)
endif()
if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING)
    add_executable(DreamscapesNativeHomeComposerTests tests/tst_native_home_composer.cpp)
    set_target_properties(DreamscapesNativeHomeComposerTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(DreamscapesNativeHomeComposerTests PRIVATE DreamscapesHomeComposerNative)
    add_test(NAME Dreamscapes.NativeHomeComposer COMMAND DreamscapesNativeHomeComposerTests)
    add_executable(DreamscapesNativeHomeComposerPromptTests tests/tst_native_home_composer_prompt.cpp)
    set_target_properties(DreamscapesNativeHomeComposerPromptTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(DreamscapesNativeHomeComposerPromptTests PRIVATE DreamscapesHomeComposerNative)
    add_test(NAME Dreamscapes.NativeHomeComposerPrompt COMMAND DreamscapesNativeHomeComposerPromptTests)
    add_executable(DreamscapesNativeHomeComposerChoiceTests tests/tst_native_home_composer_choice.cpp)
    set_target_properties(DreamscapesNativeHomeComposerChoiceTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(DreamscapesNativeHomeComposerChoiceTests PRIVATE DreamscapesHomeComposerNative)
    add_test(NAME Dreamscapes.NativeHomeComposerChoice COMMAND DreamscapesNativeHomeComposerChoiceTests)
    add_executable(DreamscapesNativeHomeComposerSeedTests tests/tst_native_home_composer_seed.cpp)
    set_target_properties(DreamscapesNativeHomeComposerSeedTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(DreamscapesNativeHomeComposerSeedTests PRIVATE DreamscapesHomeComposerNative)
    add_test(NAME Dreamscapes.NativeHomeComposerSeed COMMAND DreamscapesNativeHomeComposerSeedTests)
    add_executable(DreamscapesNativeHomePresetSaveTests tests/tst_native_home_preset_save.cpp)
    set_target_properties(DreamscapesNativeHomePresetSaveTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(DreamscapesNativeHomePresetSaveTests PRIVATE DreamscapesHomeComposerNative)
    add_test(NAME Dreamscapes.NativeHomePresetSave COMMAND DreamscapesNativeHomePresetSaveTests)
    add_executable(DreamscapesNativeHomeAttachmentsTests tests/tst_native_home_attachments.cpp)
    set_target_properties(DreamscapesNativeHomeAttachmentsTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(DreamscapesNativeHomeAttachmentsTests PRIVATE DreamscapesHomeComposerNative)
    add_test(NAME Dreamscapes.NativeHomeAttachments COMMAND DreamscapesNativeHomeAttachmentsTests)
    add_executable(DreamscapesNativeHomeComposerActionTests tests/tst_native_home_composer_action.cpp)
    set_target_properties(DreamscapesNativeHomeComposerActionTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(DreamscapesNativeHomeComposerActionTests PRIVATE DreamscapesHomeComposerNative)
    add_test(NAME Dreamscapes.NativeHomeComposerAction COMMAND DreamscapesNativeHomeComposerActionTests)
    add_executable(DreamscapesNativeHomeNegativePromptTests tests/tst_native_home_negative_prompt.cpp)
    set_target_properties(DreamscapesNativeHomeNegativePromptTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(DreamscapesNativeHomeNegativePromptTests PRIVATE DreamscapesHomeComposerNative)
    add_test(NAME Dreamscapes.NativeHomeNegativePrompt COMMAND DreamscapesNativeHomeNegativePromptTests)
    add_executable(DreamscapesNativeHomeComposerLayoutTests tests/tst_native_home_composer_layout.cpp)
    set_target_properties(DreamscapesNativeHomeComposerLayoutTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(DreamscapesNativeHomeComposerLayoutTests PRIVATE DreamscapesHomeComposerNative)
    add_test(NAME Dreamscapes.NativeHomeComposerLayout COMMAND DreamscapesNativeHomeComposerLayoutTests)
    add_executable(DreamscapesNativeHomeComposerPanelTests tests/tst_native_home_composer_panel.cpp)
    set_target_properties(DreamscapesNativeHomeComposerPanelTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(DreamscapesNativeHomeComposerPanelTests PRIVATE DreamscapesHomeComposerNative)
    add_test(NAME Dreamscapes.NativeHomeComposerPanel COMMAND DreamscapesNativeHomeComposerPanelTests)
    add_executable(DreamscapesNativeHomePresetGroupTests tests/tst_native_home_preset_group.cpp)
    set_target_properties(DreamscapesNativeHomePresetGroupTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(DreamscapesNativeHomePresetGroupTests PRIVATE DreamscapesHomeComposerNative)
    add_test(NAME Dreamscapes.NativeHomePresetGroup COMMAND DreamscapesNativeHomePresetGroupTests)
    add_executable(DreamscapesNativeHomeComposerFactoryTests tests/tst_native_home_composer_factory.cpp)
    set_target_properties(DreamscapesNativeHomeComposerFactoryTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(DreamscapesNativeHomeComposerFactoryTests PRIVATE DreamscapesHomeComposerNative)
    add_test(NAME Dreamscapes.NativeHomeComposerFactory COMMAND DreamscapesNativeHomeComposerFactoryTests)
    if(DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR AND EXISTS "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}/iiGUI/WidgetState.h")
        add_executable(DreamscapesNativeHomeComposerPromptWidgetTests tests/tst_native_home_composer_prompt_widget.cpp)
        set_target_properties(DreamscapesNativeHomeComposerPromptWidgetTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
        target_include_directories(DreamscapesNativeHomeComposerPromptWidgetTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeHomeComposerPromptWidgetTests PRIVATE DreamscapesHomeComposerNative)
        add_test(NAME Dreamscapes.NativeHomeComposerPromptWidget COMMAND DreamscapesNativeHomeComposerPromptWidgetTests)
        add_executable(DreamscapesNativeHomeComposerChoiceWidgetTests tests/tst_native_home_composer_choice_widget.cpp)
        set_target_properties(DreamscapesNativeHomeComposerChoiceWidgetTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
        target_include_directories(DreamscapesNativeHomeComposerChoiceWidgetTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeHomeComposerChoiceWidgetTests PRIVATE DreamscapesHomeComposerNative)
        add_test(NAME Dreamscapes.NativeHomeComposerChoiceWidget COMMAND DreamscapesNativeHomeComposerChoiceWidgetTests)
        add_executable(DreamscapesNativeHomeComposerSeedWidgetTests tests/tst_native_home_composer_seed_widget.cpp)
        set_target_properties(DreamscapesNativeHomeComposerSeedWidgetTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
        target_include_directories(DreamscapesNativeHomeComposerSeedWidgetTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeHomeComposerSeedWidgetTests PRIVATE DreamscapesHomeComposerNative)
        add_test(NAME Dreamscapes.NativeHomeComposerSeedWidget COMMAND DreamscapesNativeHomeComposerSeedWidgetTests)
        add_executable(DreamscapesNativeHomePresetSaveWidgetTests tests/tst_native_home_preset_save_widget.cpp)
        set_target_properties(DreamscapesNativeHomePresetSaveWidgetTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
        target_include_directories(DreamscapesNativeHomePresetSaveWidgetTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeHomePresetSaveWidgetTests PRIVATE DreamscapesHomeComposerNative)
        add_test(NAME Dreamscapes.NativeHomePresetSaveWidget COMMAND DreamscapesNativeHomePresetSaveWidgetTests)
        add_executable(DreamscapesNativeHomeAttachmentsWidgetTests tests/tst_native_home_attachments_widget.cpp)
        set_target_properties(DreamscapesNativeHomeAttachmentsWidgetTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
        target_include_directories(DreamscapesNativeHomeAttachmentsWidgetTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeHomeAttachmentsWidgetTests PRIVATE DreamscapesHomeComposerNative)
        add_test(NAME Dreamscapes.NativeHomeAttachmentsWidget COMMAND DreamscapesNativeHomeAttachmentsWidgetTests)
        add_executable(DreamscapesNativeHomeComposerActionWidgetTests tests/tst_native_home_composer_action_widget.cpp)
        set_target_properties(DreamscapesNativeHomeComposerActionWidgetTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
        target_include_directories(DreamscapesNativeHomeComposerActionWidgetTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeHomeComposerActionWidgetTests PRIVATE DreamscapesHomeComposerNative)
        add_test(NAME Dreamscapes.NativeHomeComposerActionWidget COMMAND DreamscapesNativeHomeComposerActionWidgetTests)
        add_executable(DreamscapesNativeHomeNegativePromptWidgetTests tests/tst_native_home_negative_prompt_widget.cpp)
        set_target_properties(DreamscapesNativeHomeNegativePromptWidgetTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
        target_include_directories(DreamscapesNativeHomeNegativePromptWidgetTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeHomeNegativePromptWidgetTests PRIVATE DreamscapesHomeComposerNative)
        add_test(NAME Dreamscapes.NativeHomeNegativePromptWidget COMMAND DreamscapesNativeHomeNegativePromptWidgetTests)
        add_executable(DreamscapesNativeHomeComposerGridWidgetTests tests/tst_native_home_composer_grid_widget.cpp)
        set_target_properties(DreamscapesNativeHomeComposerGridWidgetTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
        target_include_directories(DreamscapesNativeHomeComposerGridWidgetTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeHomeComposerGridWidgetTests PRIVATE DreamscapesHomeComposerNative)
        add_test(NAME Dreamscapes.NativeHomeComposerGridWidget COMMAND DreamscapesNativeHomeComposerGridWidgetTests)
        add_executable(DreamscapesNativeHomeComposerPanelWidgetTests tests/tst_native_home_composer_panel_widget.cpp)
        set_target_properties(DreamscapesNativeHomeComposerPanelWidgetTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
        target_include_directories(DreamscapesNativeHomeComposerPanelWidgetTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeHomeComposerPanelWidgetTests PRIVATE DreamscapesHomeComposerNative)
        add_test(NAME Dreamscapes.NativeHomeComposerPanelWidget COMMAND DreamscapesNativeHomeComposerPanelWidgetTests)
        add_executable(DreamscapesNativeHomePresetGroupWidgetTests tests/tst_native_home_preset_group_widget.cpp)
        set_target_properties(DreamscapesNativeHomePresetGroupWidgetTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
        target_include_directories(DreamscapesNativeHomePresetGroupWidgetTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeHomePresetGroupWidgetTests PRIVATE DreamscapesHomeComposerNative)
        add_test(NAME Dreamscapes.NativeHomePresetGroupWidget COMMAND DreamscapesNativeHomePresetGroupWidgetTests)
        add_executable(DreamscapesNativeHomeComposerSourcesWidgetTests tests/tst_native_home_composer_sources_widget.cpp)
        set_target_properties(DreamscapesNativeHomeComposerSourcesWidgetTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
        target_include_directories(DreamscapesNativeHomeComposerSourcesWidgetTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeHomeComposerSourcesWidgetTests PRIVATE DreamscapesHomeComposerNative)
        add_test(NAME Dreamscapes.NativeHomeComposerSourcesWidget COMMAND DreamscapesNativeHomeComposerSourcesWidgetTests)
        add_test(NAME Dreamscapes.NativeHomePresetGroupRendererBoundary
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_review_renderer_boundary.py"
                "${_native_home_preset_group}" "$<TARGET_FILE:DreamscapesNativeHomePresetGroupWidgetTests>" composed)
        add_test(NAME Dreamscapes.NativeHomeComposerPanelRendererBoundary
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_review_renderer_boundary.py"
                "${_native_home_composer_panel}" "$<TARGET_FILE:DreamscapesNativeHomeComposerPanelWidgetTests>" composed)
        add_test(NAME Dreamscapes.NativeHomeNegativePromptRendererBoundary
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_review_renderer_boundary.py"
                "${_native_home_negative_prompt}" "$<TARGET_FILE:DreamscapesNativeHomeNegativePromptWidgetTests>" negative)
        add_test(NAME Dreamscapes.NativeHomeComposerActionRendererBoundary
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_review_renderer_boundary.py"
                "${_native_home_composer_action}" "$<TARGET_FILE:DreamscapesNativeHomeComposerActionWidgetTests>" button)
        add_test(NAME Dreamscapes.NativeHomeAttachmentsRendererBoundary
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_review_renderer_boundary.py"
                "${_native_home_attachments}" "$<TARGET_FILE:DreamscapesNativeHomeAttachmentsWidgetTests>")
        add_test(NAME Dreamscapes.NativeHomePresetSaveRendererBoundary
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_review_renderer_boundary.py"
                "${_native_home_preset_save}" "$<TARGET_FILE:DreamscapesNativeHomePresetSaveWidgetTests>" seed)
        add_test(NAME Dreamscapes.NativeHomeComposerSeedRendererBoundary
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_review_renderer_boundary.py"
                "${_native_home_composer_seed}" "$<TARGET_FILE:DreamscapesNativeHomeComposerSeedWidgetTests>" seed)
        find_package(Python3 REQUIRED COMPONENTS Interpreter)
        add_test(NAME Dreamscapes.NativeHomeComposerPromptRendererBoundary
            COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_review_renderer_boundary.py"
                "${_native_home_composer_prompt}" "$<TARGET_FILE:DreamscapesNativeHomeComposerPromptWidgetTests>" text-editor)
        add_test(NAME Dreamscapes.NativeHomeComposerChoiceRendererBoundary
            COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_review_renderer_boundary.py"
                "${_native_home_composer_choice}" "$<TARGET_FILE:DreamscapesNativeHomeComposerChoiceWidgetTests>" menu)
        if(TARGET DreamscapesHomeComposerSession)
            add_executable(DreamscapesNativeHomeComposerPromptIntegrationTests tests/tst_native_home_composer_prompt_integration.cpp)
            set_target_properties(DreamscapesNativeHomeComposerPromptIntegrationTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
            target_include_directories(DreamscapesNativeHomeComposerPromptIntegrationTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
            target_link_libraries(DreamscapesNativeHomeComposerPromptIntegrationTests PRIVATE DreamscapesHomeComposerSession)
            add_test(NAME Dreamscapes.NativeHomeComposerPromptIntegration COMMAND DreamscapesNativeHomeComposerPromptIntegrationTests)
            add_executable(DreamscapesNativeHomeComposerChoiceIntegrationTests tests/tst_native_home_composer_choice_integration.cpp)
            set_target_properties(DreamscapesNativeHomeComposerChoiceIntegrationTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
            target_include_directories(DreamscapesNativeHomeComposerChoiceIntegrationTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
            target_link_libraries(DreamscapesNativeHomeComposerChoiceIntegrationTests PRIVATE DreamscapesHomeComposerSession)
            add_test(NAME Dreamscapes.NativeHomeComposerChoiceIntegration COMMAND DreamscapesNativeHomeComposerChoiceIntegrationTests)
        endif()
    endif()
    if(TARGET DreamscapesHomeComposerSession)
        add_executable(DreamscapesNativeHomeComposerSessionTests tests/tst_native_home_composer_session.cpp)
        set_target_properties(DreamscapesNativeHomeComposerSessionTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
        target_link_libraries(DreamscapesNativeHomeComposerSessionTests PRIVATE DreamscapesHomeComposerSession)
        add_test(NAME Dreamscapes.NativeHomeComposerSession COMMAND DreamscapesNativeHomeComposerSessionTests)
    endif()
endif()
