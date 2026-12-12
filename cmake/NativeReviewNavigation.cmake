# The application composes LVUI's collection contract with iiGUI navigation.
find_package(LVUI 0.1 CONFIG REQUIRED COMPONENTS Native HINTS "$ENV{HOME}/.local/SDK/LVUI")
find_package(iiGUI 0.5.0 CONFIG REQUIRED HINTS "$ENV{HOME}/.local/SDK/iiGUI")
add_library(DreamscapesReviewNavigationNative STATIC
    App/Dreamscapes/Views/Result/NativeReviewNavigation.h
    App/Dreamscapes/Views/Result/NativeReviewNavigation.cpp)
set_target_properties(DreamscapesReviewNavigationNative PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_compile_features(DreamscapesReviewNavigationNative PUBLIC cxx_std_23)
target_include_directories(DreamscapesReviewNavigationNative PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/App")
target_link_libraries(DreamscapesReviewNavigationNative PUBLIC DreamscapesViewModelsNative LVUI::Native iiGUI::iiGUI)

# This isolated LVUI result view remains separate from the production entry
# point until its data sources and all remaining product flows are connected.
lvui_generate(NAME NativeReviewGallery SOURCE App/Dreamscapes/Views/Result/NativeReviewGallery.lvui
    FRAMEWORK iiGUI INCLUDES Dreamscapes/Views/Result/NativeReviewGallery.h OUTPUT_VARIABLE _native_review_gallery)
lvui_generate(NAME NativeReviewGrid SOURCE App/Dreamscapes/Views/Result/NativeReviewGrid.lvui
    FRAMEWORK iiGUI INCLUDES Dreamscapes/Views/Result/NativeReviewGridView.h OUTPUT_VARIABLE _native_review_grid)
add_library(DreamscapesReviewGalleryNative STATIC
    App/Dreamscapes/Views/Result/NativeReviewContext.h
    App/Dreamscapes/Views/Result/NativeReviewContext.cpp
    App/Dreamscapes/Views/Result/NativeReviewGrid.h
    App/Dreamscapes/Views/Result/NativeReviewGrid.cpp
    App/Dreamscapes/Views/Result/NativeReviewGridImages.h
    App/Dreamscapes/Views/Result/NativeReviewGridImages.cpp
    App/Dreamscapes/Views/Result/NativeReviewGridView.h
    App/Dreamscapes/Views/Result/NativeReviewGridView.cpp
    App/Dreamscapes/Views/Result/NativeReviewGallery.h
    App/Dreamscapes/Views/Result/NativeReviewGallery.cpp
    App/Dreamscapes/Views/Result/NativeReviewGalleryView.h
    App/Dreamscapes/Views/Result/NativeReviewGalleryView.cpp
    App/Dreamscapes/Views/Result/NativeReviewCompare.h App/Dreamscapes/Views/Result/NativeReviewCompare.cpp
    App/Dreamscapes/Views/Result/NativeReviewCompareView.h App/Dreamscapes/Views/Result/NativeReviewCompareView.cpp
    "${_native_review_gallery}" "${_native_review_grid}")
set_target_properties(DreamscapesReviewGalleryNative PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_compile_features(DreamscapesReviewGalleryNative PUBLIC cxx_std_23)
target_include_directories(DreamscapesReviewGalleryNative PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(DreamscapesReviewGalleryNative PUBLIC DreamscapesReviewNavigationNative iiGUI::iiGUI)

lvui_generate(NAME NativeReviewQueue SOURCE App/Dreamscapes/Views/Result/NativeReviewQueue.lvui
    FRAMEWORK iiGUI INCLUDES Dreamscapes/Views/Result/NativeReviewQueue.h OUTPUT_VARIABLE _native_review_queue)
add_library(DreamscapesReviewQueueNative STATIC
    App/Dreamscapes/Views/Result/NativeReviewQueueView.h
    App/Dreamscapes/Views/Result/NativeReviewQueueView.cpp
    "${_native_review_queue}")
set_target_properties(DreamscapesReviewQueueNative PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_compile_features(DreamscapesReviewQueueNative PUBLIC cxx_std_23)
target_include_directories(DreamscapesReviewQueueNative PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(DreamscapesReviewQueueNative PUBLIC DreamscapesViewModelsNative LVUI::Native iiGUI::iiGUI)

add_library(DreamscapesReviewInspectorNative STATIC
    App/Dreamscapes/Views/Result/NativeReviewInspector.h
    App/Dreamscapes/Views/Result/NativeReviewInspector.cpp
    App/Dreamscapes/Views/Result/NativeReviewInspectorViewModel.h
    App/Dreamscapes/Views/Result/NativeReviewInspectorViewModel.cpp)
set_target_properties(DreamscapesReviewInspectorNative PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_compile_features(DreamscapesReviewInspectorNative PUBLIC cxx_std_23)
target_link_libraries(DreamscapesReviewInspectorNative PUBLIC DreamscapesViewModelsNative LVUI::Native iiGUI::iiGUI)

lvui_generate(NAME NativeReviewInspector SOURCE App/Dreamscapes/Views/Result/NativeReviewInspector.lvui
    FRAMEWORK iiGUI INCLUDES Dreamscapes/Views/Result/NativeReviewInspectorView.h OUTPUT_VARIABLE _native_review_inspector)
add_library(DreamscapesReviewInspectorView STATIC
    App/Dreamscapes/Views/Result/NativeReviewInspectorView.h
    App/Dreamscapes/Views/Result/NativeReviewInspectorView.cpp
    "${_native_review_inspector}")
set_target_properties(DreamscapesReviewInspectorView PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_compile_features(DreamscapesReviewInspectorView PUBLIC cxx_std_23)
target_include_directories(DreamscapesReviewInspectorView PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(DreamscapesReviewInspectorView PUBLIC DreamscapesReviewInspectorNative)

lvui_generate(NAME NativeReviewMedia SOURCE App/Dreamscapes/Views/Result/NativeReviewMedia.lvui
    FRAMEWORK iiGUI INCLUDES Dreamscapes/Views/Result/NativeReviewMediaView.h OUTPUT_VARIABLE _native_review_media)
add_library(DreamscapesReviewMediaNative STATIC
    App/Dreamscapes/Views/Result/NativeReviewMedia.h App/Dreamscapes/Views/Result/NativeReviewMedia.cpp
    App/Dreamscapes/Views/Result/NativeReviewMediaView.h App/Dreamscapes/Views/Result/NativeReviewMediaView.cpp
    "${_native_review_media}")
set_target_properties(DreamscapesReviewMediaNative PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_compile_features(DreamscapesReviewMediaNative PUBLIC cxx_std_23)
target_include_directories(DreamscapesReviewMediaNative PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/App" PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(DreamscapesReviewMediaNative PUBLIC LVUI::Native iiGUI::iiGUI)
option(DREAMSCAPES_NATIVE_REVIEW_IMAGES "Build the native result-preview provider" ON)
if(DREAMSCAPES_NATIVE_REVIEW_IMAGES)
    find_package(LVUI 0.1 CONFIG REQUIRED COMPONENTS ImageIO HINTS "$ENV{HOME}/.local/SDK/LVUI")
    find_package(iiSharedCanvasNative 0.35.39 CONFIG REQUIRED HINTS "$ENV{HOME}/.local/SDK/iiSharedCanvas")
    find_package(iiVisualCodec CONFIG REQUIRED COMPONENTS Image HINTS "$ENV{HOME}/.local/SDK/iiVisualCodec")
    find_package(iiNetwork CONFIG REQUIRED HINTS "$ENV{HOME}/.local/SDK/iiNetwork")
    find_package(iiFileProviderNative CONFIG REQUIRED HINTS
        "$ENV{HOME}/.local/SDK/iiFileProvider" "$ENV{HOME}/.local/SDK/iiFileProviderNative")
    include(CheckCXXSourceCompiles)
    include(CMakePushCheckState)
    # Older 0.1 packages lack the ICC conversion entry point used by current
    # iiSharedCanvas. Detect the header and binary together before app linking.
    cmake_push_check_state(RESET)
    set(CMAKE_REQUIRED_LIBRARIES iiImageCodec::iiImageCodec)
    unset(DREAMSCAPES_IMAGECODEC_SRGB_API CACHE)
    check_cxx_source_compiles([=[
        #include <iiImageCodec/ImageCodec.h>
        int main() { auto value = ii::image::to_srgb(ii::image::Image{}); return value ? 0 : 0; }
    ]=] DREAMSCAPES_IMAGECODEC_SRGB_API)
    cmake_pop_check_state()
    if(NOT DREAMSCAPES_IMAGECODEC_SRGB_API)
        message(FATAL_ERROR "The selected iiImageCodec package must provide the to_srgb API and implementation required by iiSharedCanvas Native")
    endif()
    cmake_push_check_state(RESET)
    set(CMAKE_REQUIRED_LIBRARIES iiSDKCore::Runtime)
    unset(DREAMSCAPES_IISDKCORE_SIGNAL_API CACHE)
    check_cxx_source_compiles([=[
        #include <iiSDKCore/Runtime/EventLoop.h>
        template<class T> concept SignalSender = requires(const T& sender,
                ii::runtime::Task task, ii::runtime::TaskToken token, ii::runtime::Clock::time_point time) {
            sender.on_signal(task);
            sender.signal(token, time);
        };
        static_assert(SignalSender<ii::runtime::EventLoop::Sender>);
        int main() { return 0; }
    ]=] DREAMSCAPES_IISDKCORE_SIGNAL_API)
    cmake_pop_check_state()
    if(NOT DREAMSCAPES_IISDKCORE_SIGNAL_API)
        message(FATAL_ERROR "The LVUI image adapter requires an iiSDKCore Runtime with EventLoop::Sender on_signal and signal")
    endif()
    # ImageIO supplies only the typed resolver contract. Compose LVUI's
    # separately replaceable application adapter with the chosen SDKs.
    if(NOT TARGET ApplicationImageIOAdapter)
        get_filename_component(_lvui_package_prefix "${LVUI_DIR}/../../.." ABSOLUTE)
        set(_lvui_image_adapter "${_lvui_package_prefix}/share/LVUI/examples/Integrations")
        if(NOT EXISTS "${_lvui_image_adapter}/CMakeLists.txt")
            message(FATAL_ERROR "The selected LVUI package must include its application image adapter")
        endif()
        function(dreamscapes_add_image_adapter)
            set(APPLICATION_COLOR_ADAPTER OFF)
            set(APPLICATION_IMAGE_ADAPTER ON)
            add_subdirectory("${_lvui_image_adapter}" "${CMAKE_CURRENT_BINARY_DIR}/native-lvui-image-adapter" EXCLUDE_FROM_ALL)
        endfunction()
        dreamscapes_add_image_adapter()
        set_target_properties(ApplicationImageIOAdapter PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    endif()
    add_library(DreamscapesNativeFileImages STATIC
        App/Dreamscapes/Native/NativeFileImages.h App/Dreamscapes/Native/NativeFileImages.cpp
        App/Dreamscapes/Native/CanvasPreviewEncoding.h App/Dreamscapes/Native/CanvasPreviewEncoding.cpp
        App/Dreamscapes/Views/Result/NativeReviewImages.h)
    add_library(DreamscapesReviewImagesNative ALIAS DreamscapesNativeFileImages)
    set_target_properties(DreamscapesNativeFileImages PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_compile_features(DreamscapesNativeFileImages PUBLIC cxx_std_23)
    target_include_directories(DreamscapesNativeFileImages PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/App")
    target_link_libraries(DreamscapesNativeFileImages PUBLIC LVUI::ImageIO iiGUI::iiGUI
        PRIVATE ApplicationImageIOAdapter iiSharedCanvas::Native iiVisualCodec::Image iiNetwork::iiNetwork iiFileProvider::Native)
    if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING)
        add_executable(DreamscapesCanvasPreviewEncodingTests tests/tst_canvas_preview_encoding.cpp)
        target_link_libraries(DreamscapesCanvasPreviewEncodingTests PRIVATE DreamscapesNativeFileImages iiImageCodec::iiImageCodec)
        add_test(NAME Dreamscapes.CanvasPreviewEncoding COMMAND DreamscapesCanvasPreviewEncodingTests)
    endif()
endif()

# The existing generation controller still publishes Qt values. Keep its
# temporary transport adapter outside the Qt-free LVUI view and model.
if(TARGET DreamscapesViewModels)
    add_library(DreamscapesReviewGenerationBridge STATIC
        App/Dreamscapes/Views/Result/NativeReviewGenerationBridge.h
        App/Dreamscapes/Views/Result/NativeReviewGenerationBridge.cpp
        App/Dreamscapes/Views/Result/NativeReviewQueueBridge.h
        App/Dreamscapes/Views/Result/NativeReviewQueueBridge.cpp)
    set_target_properties(DreamscapesReviewGenerationBridge PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_compile_features(DreamscapesReviewGenerationBridge PUBLIC cxx_std_23)
    target_link_libraries(DreamscapesReviewGenerationBridge PUBLIC DreamscapesReviewGalleryNative DreamscapesViewModels)
endif()

if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING)
    add_executable(DreamscapesNativeReviewInspectorTests tests/tst_native_review_inspector.cpp)
    set_target_properties(DreamscapesNativeReviewInspectorTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(DreamscapesNativeReviewInspectorTests PRIVATE DreamscapesReviewInspectorNative)
    add_test(NAME Dreamscapes.NativeReviewInspector COMMAND DreamscapesNativeReviewInspectorTests)
    add_executable(DreamscapesNativeReviewInspectorViewTests tests/tst_native_review_inspector_view.cpp)
    set_target_properties(DreamscapesNativeReviewInspectorViewTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(DreamscapesNativeReviewInspectorViewTests PRIVATE DreamscapesReviewInspectorView)
    if(DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR AND EXISTS "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}/iiGUI/WidgetState.h")
        target_include_directories(DreamscapesNativeReviewInspectorViewTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_compile_definitions(DreamscapesNativeReviewInspectorViewTests PRIVATE DREAMSCAPES_REVIEW_INSPECTOR_WIDGET_TEST=1)
    endif()
    add_test(NAME Dreamscapes.NativeReviewInspectorView COMMAND DreamscapesNativeReviewInspectorViewTests)
    add_executable(DreamscapesNativeReviewMediaTests tests/tst_native_review_media.cpp)
    set_target_properties(DreamscapesNativeReviewMediaTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(DreamscapesNativeReviewMediaTests PRIVATE DreamscapesReviewMediaNative)
    if(DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR AND EXISTS "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}/iiGUI/WidgetState.h")
        target_include_directories(DreamscapesNativeReviewMediaTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_compile_definitions(DreamscapesNativeReviewMediaTests PRIVATE DREAMSCAPES_REVIEW_MEDIA_WIDGET_TEST=1)
    endif()
    add_test(NAME Dreamscapes.NativeReviewMedia COMMAND DreamscapesNativeReviewMediaTests)
    if(TARGET DreamscapesReviewQtPlayback)
        add_executable(DreamscapesNativeReviewQtPlaybackTests tests/tst_native_review_qt_playback.cpp)
        set_target_properties(DreamscapesNativeReviewQtPlaybackTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
        target_link_libraries(DreamscapesNativeReviewQtPlaybackTests PRIVATE DreamscapesReviewQtPlayback)
        add_test(NAME Dreamscapes.NativeReviewQtPlayback COMMAND DreamscapesNativeReviewQtPlaybackTests)
    endif()
    add_executable(DreamscapesNativeReviewQueueTests tests/tst_native_review_queue.cpp)
    set_target_properties(DreamscapesNativeReviewQueueTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(DreamscapesNativeReviewQueueTests PRIVATE DreamscapesViewModelsNative)
    add_test(NAME Dreamscapes.NativeReviewQueue COMMAND DreamscapesNativeReviewQueueTests)
    add_executable(DreamscapesNativeReviewNavigationTests tests/tst_native_review_navigation.cpp)
    set_target_properties(DreamscapesNativeReviewNavigationTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(DreamscapesNativeReviewNavigationTests PRIVATE DreamscapesReviewNavigationNative)
    add_test(NAME Dreamscapes.NativeReviewNavigation COMMAND DreamscapesNativeReviewNavigationTests)
    add_executable(DreamscapesNativeReviewGalleryTests tests/tst_native_review_gallery.cpp)
    set_target_properties(DreamscapesNativeReviewGalleryTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(DreamscapesNativeReviewGalleryTests PRIVATE DreamscapesReviewGalleryNative)
    add_test(NAME Dreamscapes.NativeReviewGallery COMMAND DreamscapesNativeReviewGalleryTests)
    add_executable(DreamscapesNativeReviewCompareTests tests/tst_native_review_compare.cpp)
    target_link_libraries(DreamscapesNativeReviewCompareTests PRIVATE DreamscapesReviewGalleryNative)
    add_test(NAME Dreamscapes.NativeReviewCompare COMMAND DreamscapesNativeReviewCompareTests)
    add_executable(DreamscapesNativeReviewGridTests tests/tst_native_review_grid.cpp)
    set_target_properties(DreamscapesNativeReviewGridTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(DreamscapesNativeReviewGridTests PRIVATE DreamscapesReviewGalleryNative)
    if(DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR AND EXISTS "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}/iiGUI/WidgetState.h")
        target_include_directories(DreamscapesNativeReviewGridTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_compile_definitions(DreamscapesNativeReviewGridTests PRIVATE DREAMSCAPES_REVIEW_GRID_WIDGET_TEST=1)
    endif()
    add_test(NAME Dreamscapes.NativeReviewGrid COMMAND DreamscapesNativeReviewGridTests)
    add_executable(DreamscapesNativeReviewGalleryLinkTests tests/tst_native_review_gallery_link.cpp)
    set_target_properties(DreamscapesNativeReviewGalleryLinkTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(DreamscapesNativeReviewGalleryLinkTests PRIVATE DreamscapesReviewGalleryNative)
    add_test(NAME Dreamscapes.NativeReviewGalleryLink COMMAND DreamscapesNativeReviewGalleryLinkTests)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME Dreamscapes.NativeReviewInspectorRendererBoundary
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_review_renderer_boundary.py"
            "${_native_review_inspector}" "$<TARGET_FILE:DreamscapesNativeReviewInspectorViewTests>" text-editor)
    add_test(NAME Dreamscapes.NativeReviewMediaRendererBoundary
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_review_renderer_boundary.py"
            "${_native_review_media}" "$<TARGET_FILE:DreamscapesNativeReviewMediaTests>")
    add_test(NAME Dreamscapes.NativeReviewGridRendererBoundary
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_review_renderer_boundary.py"
            "${_native_review_grid}" "$<TARGET_FILE:DreamscapesNativeReviewGridTests>" grid)
    add_test(NAME Dreamscapes.NativeReviewRendererBoundary
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_review_renderer_boundary.py"
            "${_native_review_gallery}" "$<TARGET_FILE:DreamscapesNativeReviewGalleryLinkTests>")
    if(TARGET DreamscapesReviewGenerationBridge)
        add_executable(DreamscapesNativeReviewQueueBridgeTests tests/tst_native_review_queue_bridge.cpp)
        set_target_properties(DreamscapesNativeReviewQueueBridgeTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
        target_link_libraries(DreamscapesNativeReviewQueueBridgeTests PRIVATE DreamscapesReviewGenerationBridge)
        add_test(NAME Dreamscapes.NativeReviewQueueBridge COMMAND DreamscapesNativeReviewQueueBridgeTests)
        add_executable(DreamscapesNativeReviewGenerationBridgeTests tests/tst_native_review_generation_bridge.cpp)
        set_target_properties(DreamscapesNativeReviewGenerationBridgeTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
        target_link_libraries(DreamscapesNativeReviewGenerationBridgeTests PRIVATE DreamscapesReviewGenerationBridge)
        add_test(NAME Dreamscapes.NativeReviewGenerationBridge COMMAND DreamscapesNativeReviewGenerationBridgeTests)
    endif()
    # The private harness must match the selected iiGUI binary. It is opt-in
    # because installed iiGUI packages intentionally omit internal headers.
    set(DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR "" CACHE PATH
        "Matching iiGUI build/include directory for the optional headless widget test")
    if(DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR AND EXISTS "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}/iiGUI/WidgetState.h")
        add_executable(DreamscapesNativeReviewQueueWidgetTests tests/tst_native_review_queue_widget.cpp)
        set_target_properties(DreamscapesNativeReviewQueueWidgetTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
        target_include_directories(DreamscapesNativeReviewQueueWidgetTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeReviewQueueWidgetTests PRIVATE DreamscapesReviewQueueNative)
        add_test(NAME Dreamscapes.NativeReviewQueueWidget COMMAND DreamscapesNativeReviewQueueWidgetTests)
        add_test(NAME Dreamscapes.NativeReviewQueueRendererBoundary
            COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_review_renderer_boundary.py"
                "${_native_review_queue}" "$<TARGET_FILE:DreamscapesNativeReviewQueueWidgetTests>")
        if(TARGET DreamscapesReviewGenerationBridge)
            add_executable(DreamscapesNativeReviewQueueConnectedTests tests/tst_native_review_queue_connected.cpp)
            set_target_properties(DreamscapesNativeReviewQueueConnectedTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
            target_include_directories(DreamscapesNativeReviewQueueConnectedTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
            target_link_libraries(DreamscapesNativeReviewQueueConnectedTests PRIVATE
                DreamscapesReviewQueueNative DreamscapesReviewGenerationBridge)
            add_test(NAME Dreamscapes.NativeReviewQueueConnected COMMAND DreamscapesNativeReviewQueueConnectedTests)
        endif()
        add_executable(DreamscapesNativeFailureDetailsTests tests/tst_native_failure_details.cpp)
        set_target_properties(DreamscapesNativeFailureDetailsTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
        target_include_directories(DreamscapesNativeFailureDetailsTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeFailureDetailsTests PRIVATE DreamscapesFailureDetailsNative)
        add_test(NAME Dreamscapes.NativeFailureDetails COMMAND DreamscapesNativeFailureDetailsTests)
        add_test(NAME Dreamscapes.NativeFailureRendererBoundary
            COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_failure_renderer_boundary.py"
                "${_native_failure_details}" "$<TARGET_FILE:DreamscapesNativeFailureDetailsTests>")
        if(APPLE AND NOT IOS AND CMAKE_OBJCXX_COMPILER)
            add_executable(DreamscapesNativeFailureClipboardMacTests tests/tst_native_failure_clipboard_mac.mm)
            set_target_properties(DreamscapesNativeFailureClipboardMacTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF
                OBJCXX_STANDARD 23 OBJCXX_STANDARD_REQUIRED YES)
            target_include_directories(DreamscapesNativeFailureClipboardMacTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
            target_compile_options(DreamscapesNativeFailureClipboardMacTests PRIVATE -fobjc-arc)
            target_link_libraries(DreamscapesNativeFailureClipboardMacTests PRIVATE DreamscapesFailureDetailsNative "-framework AppKit")
            add_test(NAME Dreamscapes.NativeFailureClipboardMac COMMAND DreamscapesNativeFailureClipboardMacTests)
        endif()
        add_executable(DreamscapesNativeReviewGalleryWidgetTests tests/tst_native_review_gallery_widget.cpp)
        set_target_properties(DreamscapesNativeReviewGalleryWidgetTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
        target_include_directories(DreamscapesNativeReviewGalleryWidgetTests PRIVATE
            "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeReviewGalleryWidgetTests PRIVATE DreamscapesReviewGalleryNative)
        add_test(NAME Dreamscapes.NativeReviewGalleryWidget COMMAND DreamscapesNativeReviewGalleryWidgetTests)
        if(TARGET DreamscapesViewModels)
            qt_add_executable(DreamscapesNativeReviewSharedSessionTests tests/tst_native_review_shared_session.cpp
                App/Dreamscapes/Views/Result/GenerationReviewModel.h App/Dreamscapes/Views/Result/GenerationReviewModel.cpp)
            target_include_directories(DreamscapesNativeReviewSharedSessionTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
            target_link_libraries(DreamscapesNativeReviewSharedSessionTests PRIVATE DreamscapesReviewGalleryNative Qt6::Core)
            add_test(NAME Dreamscapes.NativeReviewSharedSession COMMAND DreamscapesNativeReviewSharedSessionTests)
        endif()
        if(TARGET DreamscapesReviewImagesNative)
            find_package(SQLite3 REQUIRED)
            add_executable(DreamscapesNativeReviewImageIOTests tests/tst_native_review_gallery_imageio.cpp)
            set_target_properties(DreamscapesNativeReviewImageIOTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
            target_include_directories(DreamscapesNativeReviewImageIOTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
            target_link_libraries(DreamscapesNativeReviewImageIOTests PRIVATE DreamscapesReviewGalleryNative DreamscapesReviewImagesNative)
            add_test(NAME Dreamscapes.NativeReviewImageIO COMMAND DreamscapesNativeReviewImageIOTests
                "${CMAKE_CURRENT_SOURCE_DIR}/resources/Appicon/generated/android/res/mipmap-mdpi/ic_launcher.png")
            add_test(NAME Dreamscapes.NativeReviewImageIORendererBoundary
                COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_review_renderer_boundary.py"
                    "${_native_review_gallery}" "$<TARGET_FILE:DreamscapesNativeReviewImageIOTests>")
            add_executable(DreamscapesNativeReviewIiscPreviewTests tests/tst_native_review_iisc_preview.cpp)
            set_target_properties(DreamscapesNativeReviewIiscPreviewTests PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
            target_include_directories(DreamscapesNativeReviewIiscPreviewTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
            target_link_libraries(DreamscapesNativeReviewIiscPreviewTests PRIVATE DreamscapesReviewGalleryNative
                DreamscapesReviewImagesNative iiSharedCanvas::Native iiNetwork::iiNetwork iiFileProvider::Native SQLite3::SQLite3)
            add_test(NAME Dreamscapes.NativeReviewIiscPreview COMMAND DreamscapesNativeReviewIiscPreviewTests
                "${CMAKE_CURRENT_SOURCE_DIR}/resources")
            set_tests_properties(Dreamscapes.NativeReviewIiscPreview PROPERTIES
                ENVIRONMENT "TMPDIR=${CMAKE_CURRENT_SOURCE_DIR}/resources")
            add_test(NAME Dreamscapes.NativeReviewIiscRendererBoundary
                COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_review_renderer_boundary.py"
                    "${_native_review_gallery}" "$<TARGET_FILE:DreamscapesNativeReviewIiscPreviewTests>")
        endif()
    endif()
endif()
