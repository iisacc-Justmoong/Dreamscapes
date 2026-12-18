# The migration inventory is the single source of the compiled LVUI view list.
include(cmake/AppIcons.cmake)
option(DREAMSCAPES_VIDEO_EXPORT "Enable Qt-free MP4 artboard export using iiVisualCodec Video" ON)
option(DREAMSCAPES_VIDEO_IMPORT "Enable generated video application using iiVisualCodec Video" ON)
set(DREAMSCAPES_FFMPEG_PKGCONFIG_DIR "" CACHE PATH "pkg-config directory of the LGPL iiVisualCodec FFmpeg kit")
# The account SDK is built against OpenSSL 3. Avoid loading a second major
# version into the same process; toolchains may provide static or shared libs.
find_package(OpenSSL 3.0...<4.0 REQUIRED COMPONENTS Crypto SSL)
find_package(ZLIB REQUIRED)
find_package(iiDeviceMultimedia 0.2 CONFIG REQUIRED HINTS "$ENV{HOME}/.local/SDK/iiDeviceMultimedia")
find_package(iiFileProviderObjects CONFIG REQUIRED HINTS "$ENV{HOME}/.local/SDK/iiFileProvider")
find_package(iiSocietyHelper CONFIG REQUIRED COMPONENTS Monitoring HINTS "$ENV{HOME}/.local/SDK/iiSocietyHelper")
find_package(iiLocalDiffusion 0.6.3 CONFIG REQUIRED HINTS "$ENV{HOME}/.local/SDK/iiLocalDiffusion")
find_path(DREAMSCAPES_IILD_INCLUDE_DIR Generation/ImageParameters.hpp
    HINTS "${iiLocalDiffusion_DIR}/../../.." "$ENV{HOME}/.local/SDK/iiLocalDiffusion"
    PATH_SUFFIXES include REQUIRED)
if(DREAMSCAPES_VIDEO_EXPORT OR DREAMSCAPES_VIDEO_IMPORT)
    # Prefer the SDK's own verified codec kit when the standard Workspace
    # source layout is available. Installed consumers can supply a different
    # kit explicitly or through the normal pkg-config search path.
    set(_dreamscapes_ffmpeg_pc "${DREAMSCAPES_FFMPEG_PKGCONFIG_DIR}")
    if(NOT WIN32 AND NOT _dreamscapes_ffmpeg_pc AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../SDK/iiVisualCodec/resources/dreamscapes-av-kit/lib/pkgconfig/libavcodec.pc")
        set(_dreamscapes_ffmpeg_pc "${CMAKE_CURRENT_SOURCE_DIR}/../../SDK/iiVisualCodec/resources/dreamscapes-av-kit/lib/pkgconfig")
    elseif(NOT WIN32 AND NOT _dreamscapes_ffmpeg_pc AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../SDK/iiVisualCodec/resources/dependencies/prefix/lib/pkgconfig/libavcodec.pc")
        set(_dreamscapes_ffmpeg_pc "${CMAKE_CURRENT_SOURCE_DIR}/../../SDK/iiVisualCodec/resources/dependencies/prefix/lib/pkgconfig")
    endif()
    if(_dreamscapes_ffmpeg_pc)
        if(NOT EXISTS "${_dreamscapes_ffmpeg_pc}/libavcodec.pc")
            message(FATAL_ERROR "DREAMSCAPES_FFMPEG_PKGCONFIG_DIR must contain the iiVisualCodec FFmpeg pkg-config files")
        endif()
        if(WIN32)
            set(_dreamscapes_pc_separator ";")
        else()
            set(_dreamscapes_pc_separator ":")
        endif()
        set(ENV{PKG_CONFIG_PATH} "${_dreamscapes_ffmpeg_pc}${_dreamscapes_pc_separator}$ENV{PKG_CONFIG_PATH}")
    endif()
    set(_dreamscapes_codec_hints "$ENV{HOME}/.local/SDK/iiVisualCodec")
    if(NOT WIN32)
        list(PREPEND _dreamscapes_codec_hints "${CMAKE_CURRENT_SOURCE_DIR}/../../SDK/iiVisualCodec/resources/dreamscapes-av-stage")
    endif()
    find_package(iiVisualCodec 0.5.2 CONFIG REQUIRED COMPONENTS Image Video HINTS ${_dreamscapes_codec_hints})
else()
    find_package(iiVisualCodec CONFIG REQUIRED COMPONENTS Image HINTS "$ENV{HOME}/.local/SDK/iiVisualCodec")
endif()
find_package(iiColorManager 0.1.1 CONFIG REQUIRED COMPONENTS Values iiColorManager HINTS "$ENV{HOME}/.local/SDK/iiColorManager")
find_package(iiGraphicAdjust 0.6.2 CONFIG REQUIRED HINTS "$ENV{HOME}/.local/SDK/iiGraphicAdjust")
find_package(iiMultimodalAgent 0.1 CONFIG REQUIRED COMPONENTS FailureDiagnostics HINTS "$ENV{HOME}/.local/SDK/iiMultimodalAgent")
add_library(DreamscapesNativeGenerationQueue STATIC
    App/Dreamscapes/Generation/NativeGenerationQueue.h App/Dreamscapes/Generation/NativeGenerationQueue.cpp
    App/Dreamscapes/Generation/NativeWorkerProtocol.h App/Dreamscapes/Generation/NativeWorkerProtocol.cpp
    App/Dreamscapes/Generation/NativeFailureDiagnostics.h App/Dreamscapes/Generation/NativeFailureDiagnostics.cpp)
target_compile_features(DreamscapesNativeGenerationQueue PUBLIC cxx_std_23)
target_include_directories(DreamscapesNativeGenerationQueue PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/App")
target_link_libraries(DreamscapesNativeGenerationQueue PUBLIC DreamscapesViewModelsNative iiSDKCore::Runtime
    PRIVATE iiMultimodalAgent::FailureDiagnostics iiJson::iiJson)
add_library(DreamscapesNativeGenerationReviewBridge STATIC
    App/Dreamscapes/Views/Result/NativeGenerationReviewBridge.h App/Dreamscapes/Views/Result/NativeGenerationReviewBridge.cpp)
target_compile_features(DreamscapesNativeGenerationReviewBridge PUBLIC cxx_std_23)
target_link_libraries(DreamscapesNativeGenerationReviewBridge PUBLIC DreamscapesNativeGenerationQueue DreamscapesHomeQueueNative)
if(NOT WIN32 AND NOT CMAKE_CROSSCOMPILING)
    set(_dreamscapes_native_account_hint "${CMAKE_CURRENT_SOURCE_DIR}/../../SDK/iiAccountManager/build/dreamscapes-aligned-stage")
    set(_dreamscapes_license_view_hint "${CMAKE_CURRENT_SOURCE_DIR}/../../SDK/iiLicenseManager/build/presentation-static-stage")
endif()
find_package(iiAccountManagerNative 0.2.10 CONFIG REQUIRED HINTS
    "$ENV{HOME}/.local/SDK/iiAccountManager" "${_dreamscapes_native_account_hint}")
if(NOT iiAccountManagerNative_HAS_SOCIETY_SESSION)
    message(FATAL_ERROR "Dreamscapes requires iiAccountManager Native SocietySession")
endif()
find_package(iiLicenseManagerPresentation 0.3 CONFIG REQUIRED HINTS
    "$ENV{HOME}/.local/SDK/iiLicenseManager" "${_dreamscapes_license_view_hint}")
find_package(iiLicenseManagerNative 0.3 CONFIG REQUIRED HINTS "$ENV{HOME}/.local/SDK/iiLicenseManager")
if(NOT TARGET iiLicenseManager::Trial)
    message(FATAL_ERROR "Dreamscapes requires the independent iiLicenseManager::Trial component")
endif()
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/resources/migration/view-manifest.json" _view_manifest)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/migration/view-manifest.json")
string(JSON _view_count LENGTH "${_view_manifest}" views)
if(_view_count LESS 1)
    message(FATAL_ERROR "The native view inventory is empty")
endif()
math(EXPR _view_last "${_view_count} - 1")
set(_native_view_headers "")
set(_registry_includes "")
set(_registry_cases "")
set(_registry_descriptors "")
foreach(_index RANGE 0 ${_view_last})
    string(JSON _view_name GET "${_view_manifest}" views ${_index} name)
    string(JSON _view_path GET "${_view_manifest}" views ${_index} replacement)
    # The original source is historical provenance, not a runtime route.
    set(_source_path "${_view_path}")
    # Keep historical route identifiers while resolving relocated source files.
    string(REGEX REPLACE "^src/App/" "App/Dreamscapes/" _view_path "${_view_path}")
    if(_view_name STREQUAL "NativeLayerPanel")
        lvui_generate(NAME "${_view_name}" SOURCE "${_view_path}" FRAMEWORK iiGUI
            INCLUDES Dreamscapes/Views/Editor/NativeLayerPanelView.h OUTPUT_VARIABLE _view_header)
    elseif(_view_name STREQUAL "NativeFilePanel")
        lvui_generate(NAME "${_view_name}" SOURCE "${_view_path}" FRAMEWORK iiGUI
            INCLUDES Dreamscapes/Views/Editor/NativeFilePanelView.h OUTPUT_VARIABLE _view_header)
    elseif(_view_name STREQUAL "NativeElementsPanel")
        lvui_generate(NAME "${_view_name}" SOURCE "${_view_path}" FRAMEWORK iiGUI
            INCLUDES Dreamscapes/Views/Editor/NativeElementsPanelView.h OUTPUT_VARIABLE _view_header)
    elseif(_view_name STREQUAL "NativeTextPanel")
        lvui_generate(NAME "${_view_name}" SOURCE "${_view_path}" FRAMEWORK iiGUI
            INCLUDES Dreamscapes/Views/Editor/NativeTextPanelView.h OUTPUT_VARIABLE _view_header)
    elseif(_view_name STREQUAL "NativeMaskPanel")
        lvui_generate(NAME "${_view_name}" SOURCE "${_view_path}" FRAMEWORK iiGUI
            INCLUDES Dreamscapes/Views/Editor/NativeMaskPanelView.h OUTPUT_VARIABLE _view_header)
    else()
        lvui_generate(NAME "${_view_name}" SOURCE "${_view_path}" FRAMEWORK iiGUI
            INCLUDES Dreamscapes/Native/NativeMigratedView.h OUTPUT_VARIABLE _view_header)
    endif()
    list(APPEND _native_view_headers "${_view_header}")
    string(APPEND _registry_includes "#include \"${_view_name}.generated.h\"\n")
    if(_view_name STREQUAL "NativeLayerPanel")
        string(APPEND _registry_cases "    if (key == \"${_source_path}\") return dreamscapes::editor::buildLayerPanel(builder,parent,dreamscapes::editor::LayerPanelModel::create(dreamscapes::native::DocumentSession::create()));\n")
    elseif(_view_name STREQUAL "NativeFilePanel")
        string(APPEND _registry_cases "    if (key == \"${_source_path}\") { auto panel=dreamscapes::editor::FilePanelModel::create(dreamscapes::native::DocumentSession::create(),filePanelCatalog); panel->setVisible(true); return dreamscapes::editor::buildFilePanel(builder,parent,panel); }\n")
    elseif(_view_name STREQUAL "NativeElementsPanel")
        string(APPEND _registry_cases "    if (key == \"${_source_path}\") { auto panel=dreamscapes::editor::ElementsPanelModel::create(dreamscapes::native::DocumentSession::create()); panel->setVisible(true); return dreamscapes::editor::buildElementsPanel(builder,parent,panel); }\n")
    elseif(_view_name STREQUAL "NativeTextPanel")
        string(APPEND _registry_cases "    if (key == \"${_source_path}\") { auto defaults=dreamscapes::editor::parseTextDefaults(toolCatalog); if (!defaults) return std::unexpected(defaults.error()); auto panel=dreamscapes::editor::TextToolModel::create(dreamscapes::native::DocumentSession::create(),*defaults); panel->setVisible(true); return dreamscapes::editor::buildTextPanel(builder,parent,panel); }\n")
    elseif(_view_name STREQUAL "NativeMaskPanel")
        string(APPEND _registry_cases "    if (key == \"${_source_path}\") { auto panel=dreamscapes::editor::MaskPanelModel::create(dreamscapes::native::DocumentSession::create()); panel->setVisible(true); return dreamscapes::editor::buildMaskPanel(builder,parent,panel); }\n")
    else()
        string(APPEND _registry_cases "    if (key == \"${_source_path}\") return lvui_generated::${_view_name}::build(builder,parent,[](auto &) {},nullptr,factories);\n")
    endif()
    # Both public identifiers come from the manifest. The relocated path is
    # only a build input and must not change a caller's saved view route.
    string(APPEND _registry_descriptors "        {\"${_source_path}\",\"${_source_path}\"},\n")
endforeach()
set(_native_registry "${CMAKE_CURRENT_BINARY_DIR}/NativeMigratedViewRegistry.cpp")
file(GENERATE OUTPUT "${_native_registry}" CONTENT "#include \"Dreamscapes/Native/NativeMigratedView.h\"\n#include \"NativeAssets.h\"\n${_registry_includes}\nnamespace dreamscapes::native {\nii::core::Result<void> buildMigratedView(ii::gui::WidgetBuilder &builder,ii::gui::Widget parent,std::string_view key,std::shared_ptr<MigratedViewModel> model) {\n    if (!model) return ii::core::fail(ii::core::ErrorCode::invalid_argument,\"Missing native view model\");\n    auto factories=lvui::native::BackendFactories{}.with<NativeMigratedViewBackend>([model]{return NativeMigratedViewBackend(model);});\n${_registry_cases}    return ii::core::fail(ii::core::ErrorCode::invalid_argument,\"Unknown native view\");\n}\nconst std::vector<MigratedViewDescriptor> &migratedViews() {\n    static const std::vector<MigratedViewDescriptor> views{\n${_registry_descriptors}    };\n    return views;\n}\n}\n")

lvui_generate(NAME NativeApplicationShell SOURCE App/Dreamscapes/Native/NativeApplicationShell.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Native/NativeApplicationShellView.h OUTPUT_VARIABLE _native_shell)
lvui_generate(NAME NativeHelloWorld SOURCE App/Dreamscapes/Native/NativeHelloWorld.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Native/NativeHelloWorld.h OUTPUT_VARIABLE _native_hello_world)
lvui_generate(NAME NativeRemakeStart SOURCE App/Dreamscapes/Native/NativeRemakeStart.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Native/NativeRemakeStart.h OUTPUT_VARIABLE _native_remake_start)
lvui_generate(NAME NativeRemakeNavigator SOURCE App/Dreamscapes/Native/NativeRemakeNavigator.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Native/NativeRemakeNavigator.h OUTPUT_VARIABLE _native_remake_navigator)
lvui_generate(NAME NativeRemakeCompactNavigator SOURCE App/Dreamscapes/Native/NativeRemakeCompactNavigator.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Native/NativeRemakeNavigator.h OUTPUT_VARIABLE _native_remake_compact_navigator)
lvui_generate(NAME NativeRemakeDocument SOURCE App/Dreamscapes/Native/NativeRemakeDocument.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Native/NativeRemakeDocument.h OUTPUT_VARIABLE _native_remake_document)
lvui_generate(NAME NativeRemakePreset SOURCE App/Dreamscapes/Native/NativeRemakePreset.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Native/NativeRemakePreset.h OUTPUT_VARIABLE _native_remake_preset)
lvui_generate(NAME NativeRemakeExport SOURCE App/Dreamscapes/Native/NativeRemakeExport.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Native/NativeRemakeExport.h OUTPUT_VARIABLE _native_remake_export)
lvui_generate(NAME NativeRemakeGeneration SOURCE App/Dreamscapes/Native/NativeRemakeGeneration.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Native/NativeRemakeGeneration.h OUTPUT_VARIABLE _native_remake_generation)
lvui_generate(NAME NativeRemakeVideoReview SOURCE App/Dreamscapes/Native/NativeRemakeVideoReview.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Native/NativeRemakeVideoReview.h OUTPUT_VARIABLE _native_remake_video_review)
lvui_generate(NAME NativeRemakeProperties SOURCE App/Dreamscapes/Native/NativeRemakeProperties.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Native/NativeRemakeProperties.h OUTPUT_VARIABLE _native_remake_properties)
lvui_generate(NAME NativeErrorNotification SOURCE App/Dreamscapes/Native/NativeErrorNotification.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Native/NativeErrorNotification.h OUTPUT_VARIABLE _native_error_notification)
lvui_generate(NAME NativeTitleBar SOURCE App/Dreamscapes/Native/NativeTitleBar.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Native/NativeTitleBarView.h OUTPUT_VARIABLE _native_title_bar)
lvui_generate(NAME NativeGenerationWorkspace SOURCE App/Dreamscapes/Views/Generation/NativeGenerationWorkspace.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Views/Generation/NativeGenerationWorkspaceView.h OUTPUT_VARIABLE _native_generation_workspace)
lvui_generate(NAME NativeGenerationReviewWorkspace SOURCE App/Dreamscapes/Views/Result/NativeGenerationReviewWorkspace.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Views/Result/NativeGenerationReviewWorkspace.h OUTPUT_VARIABLE _native_generation_review_workspace)
lvui_generate(NAME NativeEditorWorkspace SOURCE App/Dreamscapes/Views/Editor/NativeEditorWorkspace.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Views/Editor/NativeEditorWorkspaceView.h OUTPUT_VARIABLE _native_editor_workspace)
lvui_generate(NAME NativeCanvasPanel SOURCE App/Dreamscapes/Views/Editor/NativeCanvasPanel.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Views/Editor/NativeCanvasPanelView.h OUTPUT_VARIABLE _native_canvas_panel)
lvui_generate(NAME NativeBackgroundPanel SOURCE App/Dreamscapes/Views/Editor/NativeBackgroundPanel.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Views/Editor/NativeBackgroundPanelView.h OUTPUT_VARIABLE _native_background_panel)
lvui_generate(NAME NativeAudioPanel SOURCE App/Dreamscapes/Views/Editor/NativeAudioPanel.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Views/Editor/NativeAudioPanelView.h OUTPUT_VARIABLE _native_audio_panel)
lvui_generate(NAME NativeLightPanel SOURCE App/Dreamscapes/Views/Editor/NativeLightPanel.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Views/Editor/NativeLightPanelView.h OUTPUT_VARIABLE _native_light_panel)
lvui_generate(NAME NativeEffectsInspector SOURCE App/Dreamscapes/Views/Editor/NativeEffectsInspector.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Views/Editor/NativeEffectsInspector.h OUTPUT_VARIABLE _native_effects_inspector)
lvui_generate(NAME NativeBrushPanel SOURCE App/Dreamscapes/Views/Editor/NativeBrushPanel.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Views/Editor/NativeBrushPanelView.h OUTPUT_VARIABLE _native_brush_panel)
lvui_generate(NAME NativeSocietyLicenseGate SOURCE "${iiLicenseManagerPresentation_VIEWS_DIR}/SocietyLicenseGate.lvui" FRAMEWORK iiGUI
    INCLUDES iiLicenseManager/SocietyLicenseGateModel.h OUTPUT_VARIABLE _native_society_license_gate)
lvui_generate(NAME NativeSocietyPost SOURCE App/Dreamscapes/Views/Community/NativeSocietyPost.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Views/Community/NativeSocietyPost.h OUTPUT_VARIABLE _native_society_post)
lvui_generate(NAME NativeStorageWorkspace SOURCE App/Dreamscapes/Views/Home/NativeStorageWorkspace.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Views/Home/NativeStorageWorkspaceView.h OUTPUT_VARIABLE _native_storage_workspace)
lvui_generate(NAME NativePreferencesWorkspace SOURCE App/Dreamscapes/Views/Preferences/NativePreferencesWorkspace.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Views/Preferences/NativePreferencesWorkspaceView.h OUTPUT_VARIABLE _native_preferences_workspace)
lvui_generate(NAME NativeCanvasWorkspace SOURCE App/Dreamscapes/Views/Home/NativeCanvasWorkspace.lvui FRAMEWORK iiGUI
    INCLUDES Dreamscapes/Views/Home/NativeCanvasWorkspaceView.h OUTPUT_VARIABLE _native_canvas_workspace)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/native/preferences-categories.txt"
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/native/license-links.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/design/remake/empty-canvas.svg"
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/design/remake/figma-inventory.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/design/remake/export-profiles.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/design/remake/effects-defaults.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/viewmodels/file.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/viewmodels/tools.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/viewmodels/background-defaults.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/native/canvas-presets.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Dreamscapes/Views/Home/Data/canvas-presets.json")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/resources/design/Home/queue-ready.svg" DREAMSCAPES_QUEUE_READY_SVG)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/resources/design/remake/empty-canvas.svg" DREAMSCAPES_REMAKE_EMPTY_CANVAS_SVG)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/resources/design/remake/figma-inventory.json" DREAMSCAPES_REMAKE_INVENTORY_JSON)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/resources/design/remake/export-profiles.json" DREAMSCAPES_REMAKE_EXPORT_PROFILES_JSON)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/resources/native/preferences-categories.txt" DREAMSCAPES_PREFERENCES_CATEGORIES)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/resources/native/license-links.json" _dreamscapes_license_links)
string(JSON DREAMSCAPES_SOCIETY_ACCOUNT_URL GET "${_dreamscapes_license_links}" society)
string(JSON DREAMSCAPES_LICENSE_PRICING_URL GET "${_dreamscapes_license_links}" pricing)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/resources/native/canvas-presets.json" DREAMSCAPES_CANVAS_CATALOG)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/resources/viewmodels/file.json" DREAMSCAPES_FILE_PANEL_CATALOG)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/resources/viewmodels/tools.json" DREAMSCAPES_TOOL_CATALOG)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/resources/design/remake/effects-defaults.json" DREAMSCAPES_REMAKE_EFFECTS_CATALOG)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/resources/viewmodels/background-defaults.json" DREAMSCAPES_BACKGROUND_CATALOG)
configure_file(App/Dreamscapes/Native/NativeAssets.h.in "${CMAKE_CURRENT_BINARY_DIR}/NativeAssets.h" @ONLY)
configure_file(App/Dreamscapes/Native/NativeRemakeInventory.h.in "${CMAKE_CURRENT_BINARY_DIR}/NativeRemakeInventory.h" @ONLY)
configure_file(App/Dreamscapes/Native/NativeRemakeExportProfiles.h.in "${CMAKE_CURRENT_BINARY_DIR}/NativeRemakeExportProfiles.h" @ONLY)
add_library(DreamscapesNativeViewApp STATIC
    App/Dreamscapes/Native/NativeMigratedView.h App/Dreamscapes/Native/NativeMigratedView.cpp
    App/Dreamscapes/Generation/NativeFailureDetailsBridge.h App/Dreamscapes/Generation/NativeFailureDetailsBridge.cpp
    App/Dreamscapes/Generation/NativeFailurePresenter.h App/Dreamscapes/Generation/NativeFailurePresenter.cpp
    App/Dreamscapes/Native/NativeLaunchLicense.h App/Dreamscapes/Native/NativeLaunchLicense.cpp
    App/Dreamscapes/Native/NativeSocietyLicense.h App/Dreamscapes/Native/NativeSocietyLicense.cpp
    App/Dreamscapes/Native/NativePaidLicense.h App/Dreamscapes/Native/NativePaidLicense.cpp
    App/Dreamscapes/Native/NativeTrialLicense.h App/Dreamscapes/Native/NativeTrialLicense.cpp
    App/Dreamscapes/Native/NativeTrialStorage.h App/Dreamscapes/Native/NativeTrialStorage.cpp
    App/Dreamscapes/Native/NativeLicenseBridge.h App/Dreamscapes/Native/NativeLicenseBridge.cpp
    App/Dreamscapes/Native/NativeLicenseGateView.h App/Dreamscapes/Native/NativeLicenseGateView.cpp
    App/Dreamscapes/Native/NativeDocumentSession.h App/Dreamscapes/Native/NativeDocumentSession.cpp
    App/Dreamscapes/Native/NativeDocumentMedia.h App/Dreamscapes/Native/NativeDocumentMedia.cpp
    App/Dreamscapes/Native/NativeDocumentHistory.cpp
    App/Dreamscapes/Native/NativeDocumentMasks.cpp
    App/Dreamscapes/Native/NativeDocumentVector.cpp
    App/Dreamscapes/Native/NativeDocumentBackground.cpp
    App/Dreamscapes/Native/NativeDocumentLight.cpp
    App/Dreamscapes/Native/NativeDocumentBrush.cpp
    App/Dreamscapes/Native/NativeDocumentAudio.cpp
    App/Dreamscapes/Native/NativeCanvasFiles.h App/Dreamscapes/Native/NativeCanvasFiles.cpp
    App/Dreamscapes/Native/NativeCanvasFileModel.h App/Dreamscapes/Native/NativeCanvasFileModel.cpp
    App/Dreamscapes/Native/NativeReviewFileSave.h App/Dreamscapes/Native/NativeReviewFileSave.cpp
    App/Dreamscapes/Native/NativeSocietyStorage.h App/Dreamscapes/Native/NativeSocietyStorage.cpp
    App/Dreamscapes/Native/NativeSocietyGeneration.h App/Dreamscapes/Native/NativeSocietyGeneration.cpp
    App/Dreamscapes/Native/NativeSocietyVideoGeneration.h App/Dreamscapes/Native/NativeSocietyVideoGeneration.cpp
    App/Dreamscapes/Native/NativeGenerationStaging.h App/Dreamscapes/Native/NativeGenerationStaging.cpp
    App/Dreamscapes/Native/NativeGenerationMetadata.h App/Dreamscapes/Native/NativeGenerationMetadata.cpp
    App/Dreamscapes/Native/NativeGenerationRuntime.h App/Dreamscapes/Native/NativeGenerationRuntime.cpp
    App/Dreamscapes/Native/NativeSocietyStorageModel.h App/Dreamscapes/Native/NativeSocietyStorageModel.cpp
    App/Dreamscapes/Native/NativeSocietyHistory.h App/Dreamscapes/Native/NativeSocietyHistory.cpp
    App/Dreamscapes/Native/NativeSocietyModels.h App/Dreamscapes/Native/NativeSocietyModels.cpp
    App/Dreamscapes/Native/NativeApplicationCommand.h App/Dreamscapes/Native/NativeApplicationCommand.cpp
    App/Dreamscapes/Native/NativeHelloWorld.h App/Dreamscapes/Native/NativeHelloWorld.cpp
    App/Dreamscapes/Native/NativeRemakeStart.h App/Dreamscapes/Native/NativeRemakeStart.cpp
    App/Dreamscapes/Native/NativeRemakeNavigator.h App/Dreamscapes/Native/NativeRemakeNavigator.cpp
    App/Dreamscapes/Native/NativeRemakeDocument.h App/Dreamscapes/Native/NativeRemakeDocument.cpp
    App/Dreamscapes/Native/NativeRemakeArtboardDraft.h App/Dreamscapes/Native/NativeRemakeArtboardDraft.cpp
    App/Dreamscapes/Native/NativeArtboardExport.h App/Dreamscapes/Native/NativeArtboardExport.cpp
    App/Dreamscapes/Native/NativeArtboardExportService.h App/Dreamscapes/Native/NativeArtboardExportService.cpp
    App/Dreamscapes/Native/NativeRemakeExport.h App/Dreamscapes/Native/NativeRemakeExport.cpp
    App/Dreamscapes/Native/NativeRemakeGeneration.h App/Dreamscapes/Native/NativeRemakeGeneration.cpp
    App/Dreamscapes/Native/NativeRemakeVideoReview.h App/Dreamscapes/Native/NativeRemakeVideoReview.cpp
    App/Dreamscapes/Native/NativeRemakeProperties.h App/Dreamscapes/Native/NativeRemakeProperties.cpp
    App/Dreamscapes/Native/NativeRemakePreset.h App/Dreamscapes/Native/NativeRemakePreset.cpp
    App/Dreamscapes/Views/Home/NativeHomeLocalDraft.h App/Dreamscapes/Views/Home/NativeHomeLocalDraft.cpp
    App/Dreamscapes/Views/Home/NativeStorageWorkspace.h App/Dreamscapes/Views/Home/NativeStorageWorkspace.cpp
    App/Dreamscapes/Views/Home/NativeStorageWorkspaceView.h App/Dreamscapes/Views/Home/NativeStorageWorkspaceView.cpp
    App/Dreamscapes/Views/Home/NativeCanvasWorkspace.h App/Dreamscapes/Views/Home/NativeCanvasWorkspace.cpp
    App/Dreamscapes/Views/Home/NativeCanvasWorkspaceView.h App/Dreamscapes/Views/Home/NativeCanvasWorkspaceView.cpp
    App/Dreamscapes/Views/Generation/NativeGenerationWorkspace.h App/Dreamscapes/Views/Generation/NativeGenerationWorkspace.cpp
    App/Dreamscapes/Views/Generation/NativeGenerationWorkspaceView.h App/Dreamscapes/Views/Generation/NativeGenerationWorkspaceView.cpp
    App/Dreamscapes/Views/Result/NativeGenerationReviewWorkspace.h App/Dreamscapes/Views/Result/NativeGenerationReviewWorkspace.cpp
    App/Dreamscapes/Views/Result/NativeReviewVideoPlayback.h App/Dreamscapes/Views/Result/NativeReviewVideoPlayback.cpp
    App/Dreamscapes/Views/Editor/NativeEditorWorkspace.h App/Dreamscapes/Views/Editor/NativeEditorWorkspace.cpp
    App/Dreamscapes/Views/Editor/NativeEditorFrame.h App/Dreamscapes/Views/Editor/NativeEditorFrame.cpp
    App/Dreamscapes/Views/Editor/NativeHistogram.h App/Dreamscapes/Views/Editor/NativeHistogram.cpp
    App/Dreamscapes/Views/Editor/NativeShapeTool.h App/Dreamscapes/Views/Editor/NativeShapeTool.cpp
    App/Dreamscapes/Views/Editor/NativeTextTool.h App/Dreamscapes/Views/Editor/NativeTextTool.cpp
    App/Dreamscapes/Views/Editor/NativeTextOutline.cpp
    App/Dreamscapes/Views/Editor/NativeTextPanelView.h App/Dreamscapes/Views/Editor/NativeTextPanelView.cpp
    App/Dreamscapes/Views/Editor/NativeVectorGeometry.h App/Dreamscapes/Views/Editor/NativeVectorGeometry.cpp
    App/Dreamscapes/Views/Editor/NativeSelectionTool.h App/Dreamscapes/Views/Editor/NativeSelectionTool.cpp
    App/Dreamscapes/Views/Editor/NativeSelectionSurface.h App/Dreamscapes/Views/Editor/NativeSelectionSurface.cpp
    App/Dreamscapes/Views/Editor/NativeMaskLasso.h App/Dreamscapes/Views/Editor/NativeMaskLasso.cpp
    App/Dreamscapes/Views/Editor/NativeMaskLassoSurface.h App/Dreamscapes/Views/Editor/NativeMaskLassoSurface.cpp
    App/Dreamscapes/Views/Editor/NativeShapeSurface.h App/Dreamscapes/Views/Editor/NativeShapeSurface.cpp
    App/Dreamscapes/Views/Editor/NativeLayerPanel.h App/Dreamscapes/Views/Editor/NativeLayerPanel.cpp
    App/Dreamscapes/Views/Editor/NativeElementsPanel.h App/Dreamscapes/Views/Editor/NativeElementsPanel.cpp
    App/Dreamscapes/Views/Editor/NativeMaskPanel.h App/Dreamscapes/Views/Editor/NativeMaskPanel.cpp
    App/Dreamscapes/Views/Editor/NativeBackgroundColor.h App/Dreamscapes/Views/Editor/NativeBackgroundColor.cpp
    App/Dreamscapes/Views/Editor/NativeLightAdjustment.h App/Dreamscapes/Views/Editor/NativeLightAdjustment.cpp
    App/Dreamscapes/Views/Editor/NativeBrushStroke.h App/Dreamscapes/Views/Editor/NativeBrushStroke.cpp
    App/Dreamscapes/Views/Editor/NativeBrushQueue.h App/Dreamscapes/Views/Editor/NativeBrushQueue.cpp
    App/Dreamscapes/Views/Editor/NativeBrushTool.h App/Dreamscapes/Views/Editor/NativeBrushTool.cpp
    App/Dreamscapes/Views/Editor/NativeBrushPanelView.h App/Dreamscapes/Views/Editor/NativeBrushPanelView.cpp
    App/Dreamscapes/Views/Editor/NativeBrushSurface.h App/Dreamscapes/Views/Editor/NativeBrushSurface.cpp
    App/Dreamscapes/Views/Editor/NativeLightPanel.h App/Dreamscapes/Views/Editor/NativeLightPanel.cpp
    App/Dreamscapes/Views/Editor/NativeEffectsInspector.h App/Dreamscapes/Views/Editor/NativeEffectsInspector.cpp
    App/Dreamscapes/Views/Editor/NativeLightPanelView.h App/Dreamscapes/Views/Editor/NativeLightPanelView.cpp
    App/Dreamscapes/Views/Editor/NativeAudioTrack.h App/Dreamscapes/Views/Editor/NativeAudioTrack.cpp
    App/Dreamscapes/Views/Editor/NativeAudioPanel.h App/Dreamscapes/Views/Editor/NativeAudioPanel.cpp
    App/Dreamscapes/Views/Editor/NativeAudioPanelView.h App/Dreamscapes/Views/Editor/NativeAudioPanelView.cpp
    App/Dreamscapes/Views/Editor/NativeBackgroundPanel.h App/Dreamscapes/Views/Editor/NativeBackgroundPanel.cpp
    App/Dreamscapes/Views/Editor/NativeBackgroundPanelView.h App/Dreamscapes/Views/Editor/NativeBackgroundPanelView.cpp
    App/Dreamscapes/Views/Editor/NativeMaskPanelView.h App/Dreamscapes/Views/Editor/NativeMaskPanelView.cpp
    App/Dreamscapes/Views/Editor/NativeElementsPanelView.h App/Dreamscapes/Views/Editor/NativeElementsPanelView.cpp
    App/Dreamscapes/Views/Editor/NativeFilePanel.h App/Dreamscapes/Views/Editor/NativeFilePanel.cpp
    App/Dreamscapes/Views/Editor/NativeFilePanelView.h App/Dreamscapes/Views/Editor/NativeFilePanelView.cpp
    App/Dreamscapes/Views/Editor/NativeCanvasPanel.h App/Dreamscapes/Views/Editor/NativeCanvasPanel.cpp
    App/Dreamscapes/Views/Editor/NativeCanvasPanelView.h App/Dreamscapes/Views/Editor/NativeCanvasPanelView.cpp
    App/Dreamscapes/Views/Editor/NativeLayerPanelView.h App/Dreamscapes/Views/Editor/NativeLayerPanelView.cpp
    App/Dreamscapes/Views/Editor/NativeTimelinePanel.h App/Dreamscapes/Views/Editor/NativeTimelinePanel.cpp
    App/Dreamscapes/Views/Editor/NativeTimelinePanelView.h App/Dreamscapes/Views/Editor/NativeTimelinePanelView.cpp
    App/Dreamscapes/Views/Editor/NativeTimelinePlayback.h App/Dreamscapes/Views/Editor/NativeTimelinePlayback.cpp
    App/Dreamscapes/Views/Editor/NativeTimelineAudio.h App/Dreamscapes/Views/Editor/NativeTimelineAudio.cpp
    App/Dreamscapes/Views/Editor/NativeEditorWorkspaceView.h App/Dreamscapes/Views/Editor/NativeEditorWorkspaceView.cpp
    App/Dreamscapes/Views/Community/NativeSocietyPost.h App/Dreamscapes/Views/Community/NativeSocietyPost.cpp
    App/Dreamscapes/Generation/ModelPreferences.h App/Dreamscapes/Generation/ModelPreferences.cpp
    App/Dreamscapes/Views/Preferences/NativeGenerationPreferences.h App/Dreamscapes/Views/Preferences/NativeGenerationPreferences.cpp
    App/Dreamscapes/Views/Preferences/NativePreferencesWorkspace.h App/Dreamscapes/Views/Preferences/NativePreferencesWorkspace.cpp
    App/Dreamscapes/Views/Preferences/NativePreferencesWorkspaceView.h App/Dreamscapes/Views/Preferences/NativePreferencesWorkspaceView.cpp
    App/Dreamscapes/Native/NativeApplicationShell.h App/Dreamscapes/Native/NativeApplicationShell.cpp
    App/Dreamscapes/Native/NativeApplicationShellView.h App/Dreamscapes/Native/NativeApplicationShellView.cpp
    App/Dreamscapes/Native/NativeTitleBar.h App/Dreamscapes/Native/NativeTitleBar.cpp
    App/Dreamscapes/Native/NativeTitleBarView.h App/Dreamscapes/Native/NativeTitleBarView.cpp
    "${_native_registry}" "${_native_shell}" "${_native_hello_world}" "${_native_remake_start}" "${_native_remake_navigator}" "${_native_remake_compact_navigator}" "${_native_remake_document}" "${_native_remake_preset}" "${_native_remake_export}" "${_native_remake_generation}" "${_native_remake_video_review}" "${_native_remake_properties}" "${_native_error_notification}" "${_native_title_bar}" "${_native_generation_workspace}" "${_native_generation_review_workspace}" "${_native_editor_workspace}" "${_native_canvas_panel}" "${_native_background_panel}" "${_native_audio_panel}" "${_native_light_panel}" "${_native_effects_inspector}" "${_native_brush_panel}" "${_native_society_license_gate}" "${_native_society_post}" "${_native_storage_workspace}" "${_native_preferences_workspace}" "${_native_canvas_workspace}" ${_native_view_headers})
set_target_properties(DreamscapesNativeViewApp PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_compile_features(DreamscapesNativeViewApp PUBLIC cxx_std_23)
target_include_directories(DreamscapesNativeViewApp PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/App" PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${DREAMSCAPES_IILD_INCLUDE_DIR}")
target_link_libraries(DreamscapesNativeViewApp PUBLIC DreamscapesNativeApplicationWindow DreamscapesHomeWorkspaceNative DreamscapesReviewGalleryNative DreamscapesReviewQueueNative DreamscapesReviewInspectorView DreamscapesReviewMediaNative DreamscapesFailureDetailsNative DreamscapesNativeGenerationReviewBridge DreamscapesViewModelsNative iiSharedCanvas::Native iiFileProvider::Objects
    LVUI::LVUI LVUI::Native iiGUI::iiGUI iiSDKCore::Runtime iiSocietyHelper::Monitoring iiSocietyContainer::FileTree
    iiAccountManager::Native iiLicenseManager::Presentation iiLicenseManager::Trial iiColorManager::iiColorManager iiGraphicAdjust::iiGraphicAdjust iiDeviceMultimedia::iiDeviceMultimedia OpenSSL::Crypto)
target_link_libraries(DreamscapesNativeViewApp PRIVATE iiNetwork::iiNetwork)
if(APPLE)
    target_link_libraries(DreamscapesNativeViewApp PRIVATE "-framework CoreText" "-framework CoreGraphics" "-framework CoreFoundation")
endif()
if(WIN32)
    target_link_libraries(DreamscapesNativeViewApp PRIVATE ole32)
endif()
target_link_libraries(DreamscapesNativeViewApp PRIVATE iiLocalDiffusion::ModelPackaging iiVisualCodec::Image iiJson::iiJson ZLIB::ZLIB)
set_property(SOURCE App/Dreamscapes/Native/NativeArtboardExport.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    DREAMSCAPES_VIDEO_EXPORT=$<BOOL:${DREAMSCAPES_VIDEO_EXPORT}>)
set_property(SOURCE App/Dreamscapes/Native/NativeCanvasFiles.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    DREAMSCAPES_VIDEO_IMPORT=$<BOOL:${DREAMSCAPES_VIDEO_IMPORT}>)
set_property(SOURCE App/Dreamscapes/Views/Result/NativeReviewVideoPlayback.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    DREAMSCAPES_VIDEO_IMPORT=$<BOOL:${DREAMSCAPES_VIDEO_IMPORT}>)
set_property(SOURCE App/Dreamscapes/Native/NativeDocumentMedia.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    DREAMSCAPES_DOCUMENT_VIDEO=$<OR:$<BOOL:${DREAMSCAPES_VIDEO_IMPORT}>,$<BOOL:${DREAMSCAPES_VIDEO_EXPORT}>>)
if(DREAMSCAPES_VIDEO_EXPORT OR DREAMSCAPES_VIDEO_IMPORT)
    target_link_libraries(DreamscapesNativeViewApp PRIVATE iiVisualCodec::Video)
endif()
if(DREAMSCAPES_VIDEO_IMPORT)
    target_sources(DreamscapesNativeViewApp PRIVATE
        App/Dreamscapes/Views/Result/NativeReviewVideoAudio.h App/Dreamscapes/Views/Result/NativeReviewVideoAudio.cpp)
endif()

# The desktop agent adapter uses the same native export worker as the GUI.
# Mobile and web builds do not expose a process-stdio or local-socket server.
if(NOT IOS AND NOT ANDROID AND NOT EMSCRIPTEN)
    set(_dreamscapes_agent_hints "$ENV{HOME}/.local/SDK/iiAgentApplicationInterface")
    if(NOT WIN32 AND NOT CMAKE_CROSSCOMPILING)
        list(PREPEND _dreamscapes_agent_hints "${CMAKE_CURRENT_SOURCE_DIR}/../../SDK/iiAgentApplicationInterface/resources/dependencies/dreamscapes-agent-stage")
    endif()
    find_package(iiAgentApplicationInterface 0.1 CONFIG REQUIRED HINTS ${_dreamscapes_agent_hints})
    # A static SDK exposes its shared precision backend as an imported target.
    # On Windows that runtime is in bin/, while the static archive is in lib/.
    if(TARGET iiagent_precision_backend)
        set(_dreamscapes_agent_precision "$<TARGET_FILE:iiagent_precision_backend>")
    elseif(WIN32)
        # Cargo's Windows cdylib has no CMake library prefix, including for
        # MinGW. Copy the filename actually imported by the shared agent DLL.
        set(_dreamscapes_agent_precision "$<TARGET_FILE_DIR:iiAgentApplicationInterface::iiAgentApplicationInterface>/iiagent_precision_schema.dll")
    else()
        set(_dreamscapes_agent_precision "$<TARGET_FILE_DIR:iiAgentApplicationInterface::iiAgentApplicationInterface>/${CMAKE_SHARED_LIBRARY_PREFIX}iiagent_precision_schema${CMAKE_SHARED_LIBRARY_SUFFIX}")
    endif()
    target_sources(DreamscapesNativeViewApp PRIVATE
        App/Dreamscapes/Native/NativeExportAgent.h App/Dreamscapes/Native/NativeExportAgent.cpp
        App/Dreamscapes/Native/NativeExportCli.cpp
        App/Dreamscapes/Native/NativeExportIpc.h App/Dreamscapes/Native/NativeExportIpc.cpp
        App/Dreamscapes/Native/NativeExportMcp.h App/Dreamscapes/Native/NativeExportMcp.cpp)
    target_link_libraries(DreamscapesNativeViewApp PRIVATE iiAgentApplicationInterface::iiAgentApplicationInterface)
    set(DREAMSCAPES_NATIVE_EXPORT_AGENT ON)
endif()

option(IISACC_FIRST_LAUNCH_PING "Enable anonymous first-launch reporting after policy publication" OFF)
option(IISACC_DIRECT_DISTRIBUTION "Build for verified direct distribution" OFF)
set(IISACC_FIRST_LAUNCH_ENDPOINT "https://iisacc.com/api/install/first-launch" CACHE STRING "Anonymous report endpoint")
if(NOT IISACC_FIRST_LAUNCH_ENDPOINT MATCHES "^https://[A-Za-z0-9.-]+(:[0-9]+)?/[A-Za-z0-9/_-]+$")
    message(FATAL_ERROR "First-launch endpoint must be a plain HTTPS URL")
endif()
add_executable(Dreamscapes MACOSX_BUNDLE App/Dreamscapes/Native/NativeMain.cpp)
target_sources(Dreamscapes PRIVATE App/FirstLaunchMetrics.h App/FirstLaunchMetrics.cpp)
target_link_libraries(Dreamscapes PRIVATE iiNetwork::iiNetwork)
if(IISACC_FIRST_LAUNCH_PING AND IISACC_DIRECT_DISTRIBUTION AND
   ((APPLE AND NOT IOS) OR (WIN32 AND NOT WINDOWS_STORE)))
    target_compile_definitions(Dreamscapes PRIVATE IISACC_FIRST_LAUNCH_ENABLED=1
        IISACC_FIRST_LAUNCH_VERSION="${PROJECT_VERSION}" IISACC_FIRST_LAUNCH_ENDPOINT="${IISACC_FIRST_LAUNCH_ENDPOINT}")
endif()
target_compile_definitions(Dreamscapes PRIVATE
    DREAMSCAPES_VERSION_MAJOR=${PROJECT_VERSION_MAJOR})
if(DREAMSCAPES_NATIVE_EXPORT_AGENT)
    target_compile_definitions(Dreamscapes PRIVATE DREAMSCAPES_NATIVE_EXPORT_AGENT=1)
    set(_dreamscapes_export_python "${CMAKE_CURRENT_SOURCE_DIR}/App/Dreamscapes/Agent/dreamscapes_export.py")
    if(APPLE AND NOT IOS)
        target_sources(Dreamscapes PRIVATE "${_dreamscapes_export_python}")
        set_source_files_properties("${_dreamscapes_export_python}" PROPERTIES MACOSX_PACKAGE_LOCATION "Resources/Agent")
    else()
        add_custom_command(TARGET Dreamscapes POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:Dreamscapes>/agent"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${_dreamscapes_export_python}" "$<TARGET_FILE_DIR:Dreamscapes>/agent/dreamscapes_export.py"
            VERBATIM)
    endif()
endif()
if(WIN32)
    target_link_libraries(Dreamscapes PRIVATE advapi32)
endif()
if(APPLE AND NOT IOS)
    find_package(iiUpdateManagerNative CONFIG REQUIRED HINTS
        "${CMAKE_CURRENT_SOURCE_DIR}/resources/dependencies/iiUpdateManager-lifecycle")
    target_link_libraries(Dreamscapes PRIVATE iiUpdateManager::Native)
endif()
set_target_properties(Dreamscapes PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.iisacc.dreamscapes" MACOSX_BUNDLE_BUNDLE_NAME "iisacc Dreamscapes"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}" MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")
dreamscapes_add_native_app_icons(Dreamscapes)
if(APPLE AND NOT IOS)
    set(SOCIETY_MAC_APP_GROUP "group.com.iisacc.society" CACHE STRING "Same signed App Group as Society on macOS")
    set(_dreamscapes_mac_entitlements "${CMAKE_CURRENT_BINARY_DIR}/Dreamscapes-Mac.entitlements")
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/App/platform/macos/App.entitlements.in"
        "${_dreamscapes_mac_entitlements}" @ONLY)
    set_property(TARGET Dreamscapes APPEND PROPERTY LINK_DEPENDS "${_dreamscapes_mac_entitlements}")
    set_target_properties(Dreamscapes PROPERTIES
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/cmake/NativeInfo.plist.in")
    if(iiGUI_NATIVE_RESOURCES)
        target_sources(Dreamscapes PRIVATE ${iiGUI_NATIVE_RESOURCES})
        set_source_files_properties(${iiGUI_NATIVE_RESOURCES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    endif()
endif()
target_compile_features(Dreamscapes PRIVATE cxx_std_23)
target_include_directories(Dreamscapes PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(Dreamscapes PRIVATE DreamscapesNativeViewApp DreamscapesNativeApplicationRuntime)
set(DREAMSCAPES_DIFFUSION_EXECUTABLE "" CACHE FILEPATH "iiLocalDiffusion launcher for the native app")
set(_dreamscapes_worker "${DREAMSCAPES_DIFFUSION_EXECUTABLE}")
if(NOT _dreamscapes_worker AND NOT IOS AND NOT ANDROID AND NOT EMSCRIPTEN)
    set(_dreamscapes_worker_names iild-generate)
    if(WIN32)
        list(PREPEND _dreamscapes_worker_names iild-generate.exe)
    endif()
    find_program(_dreamscapes_package_worker NAMES ${_dreamscapes_worker_names}
        PATHS "${iiLocalDiffusion_DIR}/../../../bin" NO_DEFAULT_PATH NO_CACHE)
    set(_dreamscapes_worker "${_dreamscapes_package_worker}")
    get_filename_component(_dreamscapes_worker_dir "${_dreamscapes_worker}" DIRECTORY)
    if(NOT _dreamscapes_worker OR NOT EXISTS "${_dreamscapes_worker_dir}/iild-generate.capabilities.json")
        message(FATAL_ERROR "iiLocalDiffusion 0.6.3 or newer must provide its generation worker, or DREAMSCAPES_DIFFUSION_EXECUTABLE must be set explicitly")
    endif()
    target_compile_definitions(Dreamscapes PRIVATE DREAMSCAPES_DIFFUSION_PACKAGE_WORKER=1)
endif()
if(_dreamscapes_worker)
    cmake_path(SET _dreamscapes_worker NORMALIZE "${_dreamscapes_worker}")
    target_compile_definitions(Dreamscapes PRIVATE "DREAMSCAPES_DIFFUSION_EXECUTABLE=\"${_dreamscapes_worker}\"")
endif()
if(NOT IOS AND NOT ANDROID AND NOT EMSCRIPTEN)
    find_package(iiSocietyHelperNative 0.12.1 CONFIG REQUIRED HINTS "$ENV{HOME}/.local/SDK/iiSocietyHelper")
    add_library(DreamscapesNativeSocietyDaemon STATIC
        App/Dreamscapes/Native/NativeSocietyDaemon.h App/Dreamscapes/Native/NativeSocietyDaemon.cpp)
    target_link_libraries(DreamscapesNativeSocietyDaemon PRIVATE
        DreamscapesNativeViewApp iiSocietyHelperNative::ResidentClient iiJson::iiJson)
    target_link_libraries(Dreamscapes PRIVATE DreamscapesNativeSocietyDaemon)
    add_library(DreamscapesNativeResidentCommand STATIC
        App/Dreamscapes/Native/NativeResidentCommand.h App/Dreamscapes/Native/NativeResidentCommand.cpp)
    target_compile_features(DreamscapesNativeResidentCommand PUBLIC cxx_std_23)
    target_include_directories(DreamscapesNativeResidentCommand PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/App")
    target_link_libraries(DreamscapesNativeResidentCommand PRIVATE iiSocietyHelperNative::ResidentClient iiJson::CoreValue)
    target_link_libraries(Dreamscapes PRIVATE DreamscapesNativeResidentCommand)
    target_compile_definitions(Dreamscapes PRIVATE DREAMSCAPES_NATIVE_RESIDENT_CLIENT=1)
    if(APPLE)
        target_link_options(Dreamscapes PRIVATE "LINKER:-rpath,@executable_path/../Frameworks")
        add_custom_command(TARGET Dreamscapes POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_BUNDLE_DIR:Dreamscapes>/Contents/Frameworks"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:iiSocietyHelperNative::ResidentClient>"
                "$<TARGET_BUNDLE_DIR:Dreamscapes>/Contents/Frameworks/$<TARGET_SONAME_FILE_NAME:iiSocietyHelperNative::ResidentClient>"
            VERBATIM)
    elseif(WIN32)
        add_custom_command(TARGET Dreamscapes POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:iiSocietyHelperNative::ResidentClient>" "$<TARGET_FILE_DIR:Dreamscapes>"
            VERBATIM)
    elseif(UNIX)
        set_property(TARGET Dreamscapes APPEND PROPERTY BUILD_RPATH "$ORIGIN")
        set_property(TARGET Dreamscapes APPEND PROPERTY INSTALL_RPATH "$ORIGIN")
        add_custom_command(TARGET Dreamscapes POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:iiSocietyHelperNative::ResidentClient>"
                "$<TARGET_FILE_DIR:Dreamscapes>/$<TARGET_SONAME_FILE_NAME:iiSocietyHelperNative::ResidentClient>"
            VERBATIM)
    endif()
endif()
if(TARGET DreamscapesNativeFileImages)
    target_link_libraries(Dreamscapes PRIVATE DreamscapesNativeFileImages)
    target_compile_definitions(Dreamscapes PRIVATE DREAMSCAPES_NATIVE_REVIEW_IMAGES=1)
endif()
if(DREAMSCAPES_NATIVE_EXPORT_AGENT AND (WIN32 OR (UNIX AND NOT APPLE)))
    get_target_property(_dreamscapes_agent_type iiAgentApplicationInterface::iiAgentApplicationInterface TYPE)
    if(_dreamscapes_agent_type STREQUAL "SHARED_LIBRARY")
        add_custom_command(TARGET Dreamscapes POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:iiAgentApplicationInterface::iiAgentApplicationInterface>"
                "$<TARGET_FILE_DIR:Dreamscapes>" VERBATIM)
    endif()
    add_custom_command(TARGET Dreamscapes POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${_dreamscapes_agent_precision}"
            "$<TARGET_FILE_DIR:Dreamscapes>" VERBATIM)
endif()
if(APPLE AND NOT IOS)
    find_program(DREAMSCAPES_CODESIGN_EXECUTABLE codesign REQUIRED)
    # The bundle is searched before SDK paths. Refresh each selected shared
    # library before signing so a prior build cannot substitute an older ABI.
    set(_dreamscapes_shared_bundle_libraries "")
    set(_dreamscapes_bundle_targets LVUI::LVUI LVUI::Native iiAccountManager::Native iiUpdateManager::Native)
    if(DREAMSCAPES_NATIVE_EXPORT_AGENT)
        list(APPEND _dreamscapes_bundle_targets iiAgentApplicationInterface::iiAgentApplicationInterface)
    endif()
    foreach(_dreamscapes_bundle_target IN LISTS _dreamscapes_bundle_targets)
        get_target_property(_dreamscapes_bundle_type ${_dreamscapes_bundle_target} TYPE)
        if(_dreamscapes_bundle_type STREQUAL "SHARED_LIBRARY")
            list(APPEND _dreamscapes_shared_bundle_libraries "$<TARGET_FILE:${_dreamscapes_bundle_target}>")
            add_custom_command(TARGET Dreamscapes POST_BUILD
                COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_BUNDLE_DIR:Dreamscapes>/Contents/Frameworks"
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:${_dreamscapes_bundle_target}>"
                    "$<TARGET_BUNDLE_DIR:Dreamscapes>/Contents/Frameworks/$<TARGET_SONAME_FILE_NAME:${_dreamscapes_bundle_target}>"
                VERBATIM)
        endif()
    endforeach()
    # These dependencies are also linked by the executable. A persistent
    # development bundle can otherwise retain a previous SDK generation ahead
    # of the CMake-selected package in its executable-relative search path.
    set(_dreamscapes_runtime_bundle_pairs "")
    foreach(_dreamscapes_bundle_target IN ITEMS iiSDKCore::iiSDKCore iiSDKCore::Observation
            iiSharedCanvas::Native iiPaintEngine::iiPaintEngine)
        if(TARGET ${_dreamscapes_bundle_target})
            get_target_property(_dreamscapes_bundle_type ${_dreamscapes_bundle_target} TYPE)
            if(_dreamscapes_bundle_type STREQUAL "SHARED_LIBRARY")
                list(APPEND _dreamscapes_runtime_bundle_pairs "$<TARGET_FILE:${_dreamscapes_bundle_target}>"
                    "$<TARGET_SONAME_FILE_NAME:${_dreamscapes_bundle_target}>")
                add_custom_command(TARGET Dreamscapes POST_BUILD
                    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_BUNDLE_DIR:Dreamscapes>/Contents/Frameworks"
                    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:${_dreamscapes_bundle_target}>"
                        "$<TARGET_BUNDLE_DIR:Dreamscapes>/Contents/Frameworks/$<TARGET_SONAME_FILE_NAME:${_dreamscapes_bundle_target}>"
                    VERBATIM)
            endif()
        endif()
    endforeach()
    if(DREAMSCAPES_NATIVE_EXPORT_AGENT)
        list(APPEND _dreamscapes_runtime_bundle_pairs "${_dreamscapes_agent_precision}" "${CMAKE_SHARED_LIBRARY_PREFIX}iiagent_precision_schema${CMAKE_SHARED_LIBRARY_SUFFIX}")
        add_custom_command(TARGET Dreamscapes POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_BUNDLE_DIR:Dreamscapes>/Contents/Frameworks"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${_dreamscapes_agent_precision}"
                "$<TARGET_BUNDLE_DIR:Dreamscapes>/Contents/Frameworks/${CMAKE_SHARED_LIBRARY_PREFIX}iiagent_precision_schema${CMAKE_SHARED_LIBRARY_SUFFIX}"
            VERBATIM)
    endif()
    set(DREAMSCAPES_MACOS_RUNTIME_SNAPSHOT "" CACHE FILEPATH
        "Explicit snapshot of the dylibs selected for a self-contained macOS distribution")
    if(DREAMSCAPES_MACOS_RUNTIME_SNAPSHOT)
        find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
        set_property(TARGET Dreamscapes APPEND PROPERTY LINK_DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/cmake/bundle_native_runtime.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/cmake/single-app/deploy_macos.py"
            "${DREAMSCAPES_MACOS_RUNTIME_SNAPSHOT}")
        add_custom_command(TARGET Dreamscapes POST_BUILD
            COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/cmake/bundle_native_runtime.py"
                "$<TARGET_BUNDLE_DIR:Dreamscapes>" "${DREAMSCAPES_MACOS_RUNTIME_SNAPSHOT}"
            VERBATIM)
    endif()
    # The shared build directory can contain a prior bundle signature. Replace
    # it after linking so it matches the new native executable and resources.
    option(DREAMSCAPES_UNSIGNED_BUILD_VERIFICATION "Skip ad-hoc signing for unsigned build verification" OFF)
    if(DREAMSCAPES_UNSIGNED_BUILD_VERIFICATION)
        # Apple Silicon's linker otherwise adds its own ad-hoc signature even
        # when the explicit post-build codesign step is skipped.
        target_link_options(Dreamscapes PRIVATE "LINKER:-no_adhoc_codesign")
    endif()
    if(NOT DREAMSCAPES_UNSIGNED_BUILD_VERIFICATION)
    add_custom_command(TARGET Dreamscapes POST_BUILD
        COMMAND "${DREAMSCAPES_CODESIGN_EXECUTABLE}" --force --deep --sign -
            --entitlements "${_dreamscapes_mac_entitlements}" "$<TARGET_BUNDLE_DIR:Dreamscapes>"
        VERBATIM)
    endif()
    if(BUILD_TESTING AND _dreamscapes_shared_bundle_libraries)
        find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
        add_test(NAME Dreamscapes.NativeLvuiPackage
            COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_lvui_packaging.py"
                "$<TARGET_BUNDLE_DIR:Dreamscapes>" ${_dreamscapes_shared_bundle_libraries})
        if(_dreamscapes_runtime_bundle_pairs)
            add_test(NAME Dreamscapes.NativeBundleRuntime
                COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_bundle_runtime.py"
                    "$<TARGET_BUNDLE_DIR:Dreamscapes>" ${_dreamscapes_runtime_bundle_pairs})
        endif()
    endif()
endif()

if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING)
    add_executable(DreamscapesFirstLaunchMetricsTests tests/first_launch_metrics.cpp App/FirstLaunchMetrics.cpp)
    target_compile_features(DreamscapesFirstLaunchMetricsTests PRIVATE cxx_std_23)
    target_include_directories(DreamscapesFirstLaunchMetricsTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/App")
    target_compile_definitions(DreamscapesFirstLaunchMetricsTests PRIVATE IISACC_FIRST_LAUNCH_TESTING=1)
    target_link_libraries(DreamscapesFirstLaunchMetricsTests PRIVATE iiNetwork::iiNetwork)
    add_test(NAME Dreamscapes.FirstLaunchMetrics COMMAND DreamscapesFirstLaunchMetricsTests)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    if((APPLE AND NOT IOS) OR WIN32)
        add_test(NAME Dreamscapes.FirstLaunchTransport COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_first_launch_transport.py"
            "$<TARGET_FILE:DreamscapesFirstLaunchMetricsTests>" "${CMAKE_CURRENT_SOURCE_DIR}/resources")
    endif()
    add_executable(DreamscapesErrorNotificationQueueTests tests/tst_error_notification_queue.cpp)
    target_compile_features(DreamscapesErrorNotificationQueueTests PRIVATE cxx_std_23)
    target_include_directories(DreamscapesErrorNotificationQueueTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/App")
    add_test(NAME Dreamscapes.ErrorNotificationQueue COMMAND DreamscapesErrorNotificationQueueTests)
    if(TARGET DreamscapesNativeResidentCommand)
        add_executable(DreamscapesNativeResidentValidationTests tests/tst_native_resident_validation.cpp)
        target_link_libraries(DreamscapesNativeResidentValidationTests PRIVATE DreamscapesNativeResidentCommand)
        add_test(NAME Dreamscapes.NativeResidentValidation COMMAND DreamscapesNativeResidentValidationTests)
    endif()
    if(UNIX AND TARGET DreamscapesNativeResidentCommand)
        find_package(Threads REQUIRED)
        add_executable(DreamscapesNativeResidentCommandTests tests/tst_native_resident_command.cpp)
        target_link_libraries(DreamscapesNativeResidentCommandTests PRIVATE DreamscapesNativeResidentCommand iiJson::CoreValue Threads::Threads)
        target_compile_definitions(DreamscapesNativeResidentCommandTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
        add_test(NAME Dreamscapes.NativeResidentCommand COMMAND DreamscapesNativeResidentCommandTests)
    endif()
    add_executable(DreamscapesNativeWorkerProtocolTests tests/tst_native_worker_protocol.cpp)
    target_link_libraries(DreamscapesNativeWorkerProtocolTests PRIVATE DreamscapesNativeGenerationQueue iiJson::iiJson)
    add_test(NAME Dreamscapes.NativeWorkerProtocol COMMAND DreamscapesNativeWorkerProtocolTests)
    add_executable(DreamscapesNativeFailureDiagnosticsTests tests/tst_native_failure_diagnostics.cpp)
    target_link_libraries(DreamscapesNativeFailureDiagnosticsTests PRIVATE DreamscapesNativeGenerationQueue)
    add_test(NAME Dreamscapes.NativeFailureDiagnostics COMMAND DreamscapesNativeFailureDiagnosticsTests)
    add_executable(DreamscapesNativeFailureBridgeTests tests/tst_native_failure_bridge.cpp)
    target_link_libraries(DreamscapesNativeFailureBridgeTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeFailureBridge COMMAND DreamscapesNativeFailureBridgeTests)
    add_executable(DreamscapesNativeGenerationQueueTests tests/tst_native_generation_queue.cpp)
    target_link_libraries(DreamscapesNativeGenerationQueueTests PRIVATE DreamscapesNativeGenerationQueue)
    add_test(NAME Dreamscapes.NativeGenerationQueue COMMAND DreamscapesNativeGenerationQueueTests)
    add_executable(DreamscapesNativeGenerationReviewBridgeTests tests/tst_native_generation_review_bridge.cpp)
    target_link_libraries(DreamscapesNativeGenerationReviewBridgeTests PRIVATE DreamscapesNativeGenerationReviewBridge)
    add_test(NAME Dreamscapes.NativeGenerationReviewBridge COMMAND DreamscapesNativeGenerationReviewBridgeTests)
    add_executable(DreamscapesNativeGenerationShellTests tests/tst_native_generation_shell.cpp)
    target_include_directories(DreamscapesNativeGenerationShellTests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(DreamscapesNativeGenerationShellTests PRIVATE DreamscapesNativeViewApp DreamscapesNativeGenerationReviewBridge)
    add_test(NAME Dreamscapes.NativeGenerationShell COMMAND DreamscapesNativeGenerationShellTests)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME Dreamscapes.NativeViewConversion COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_view_conversion.py")
    set(_native_binary_test_args)
    if(WIN32 AND CMAKE_LINKER)
        get_filename_component(_native_binary_linker "${CMAKE_LINKER}" NAME)
        string(TOLOWER "${_native_binary_linker}" _native_binary_linker)
        if(_native_binary_linker MATCHES "^link(\\.exe)?$")
            list(APPEND _native_binary_test_args --msvc-linker "${CMAKE_LINKER}")
        endif()
    endif()
    add_test(NAME Dreamscapes.NativeViewAppBinary COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_app_binary.py" "$<TARGET_FILE:Dreamscapes>"
        ${_native_binary_test_args})
    set_tests_properties(Dreamscapes.NativeViewAppBinary PROPERTIES SKIP_RETURN_CODE 77)
    if(APPLE AND NOT IOS)
        add_test(NAME Dreamscapes.NativeSymbolBindings COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_symbol_bindings.py" "$<TARGET_BUNDLE_DIR:Dreamscapes>")
    endif()
    add_test(NAME Dreamscapes.WindowsPEDependencies COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_windows_pe_dependencies.py")
    if(WIN32 AND CMAKE_GENERATOR STREQUAL "Ninja" AND CMAKE_OBJDUMP AND
       _dreamscapes_agent_type STREQUAL "SHARED_LIBRARY")
        add_test(NAME Dreamscapes.WindowsAgentPrecisionRuntime COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_windows_agent_precision.py"
            --build-dir "${CMAKE_BINARY_DIR}"
            --agent-dll "$<TARGET_FILE:iiAgentApplicationInterface::iiAgentApplicationInterface>"
            --objdump "${CMAKE_OBJDUMP}" --ninja "${CMAKE_MAKE_PROGRAM}")
    endif()
    if(DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR AND EXISTS "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}/iiGUI/WidgetState.h")
        add_executable(DreamscapesNativeHomeLandingWidgetTests tests/tst_native_home_landing_widget.cpp)
        target_include_directories(DreamscapesNativeHomeLandingWidgetTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeHomeLandingWidgetTests PRIVATE DreamscapesNativeViewApp)
        add_test(NAME Dreamscapes.NativeHomeLandingWidget COMMAND DreamscapesNativeHomeLandingWidgetTests
            "${CMAKE_CURRENT_SOURCE_DIR}/resources/design/Home/queue-ready.svg")
        add_executable(DreamscapesNativeRemakeStartTests tests/tst_native_remake_start.cpp)
        target_include_directories(DreamscapesNativeRemakeStartTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeRemakeStartTests PRIVATE DreamscapesNativeViewApp)
        add_test(NAME Dreamscapes.NativeRemakeStart COMMAND DreamscapesNativeRemakeStartTests
            "${CMAKE_CURRENT_SOURCE_DIR}/resources/design/remake/empty-canvas.svg"
            "${CMAKE_CURRENT_SOURCE_DIR}/resources/design/Home/queue-ready.svg")
        add_executable(DreamscapesNativeRemakeNavigatorTests tests/tst_native_remake_navigator.cpp)
        target_include_directories(DreamscapesNativeRemakeNavigatorTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeRemakeNavigatorTests PRIVATE DreamscapesNativeViewApp)
        add_test(NAME Dreamscapes.NativeRemakeNavigator COMMAND DreamscapesNativeRemakeNavigatorTests)
        add_executable(DreamscapesNativeRemakePresetTests tests/tst_native_remake_preset.cpp)
        target_include_directories(DreamscapesNativeRemakePresetTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeRemakePresetTests PRIVATE DreamscapesNativeViewApp)
        add_test(NAME Dreamscapes.NativeRemakePreset COMMAND DreamscapesNativeRemakePresetTests
            "${CMAKE_CURRENT_SOURCE_DIR}/resources/native/canvas-presets.json")
        add_executable(DreamscapesNativeRemakeExportTests tests/tst_native_remake_export.cpp)
        target_include_directories(DreamscapesNativeRemakeExportTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_compile_definitions(DreamscapesNativeRemakeExportTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
        target_link_libraries(DreamscapesNativeRemakeExportTests PRIVATE DreamscapesNativeViewApp)
        add_test(NAME Dreamscapes.NativeRemakeExport COMMAND DreamscapesNativeRemakeExportTests)
        add_executable(DreamscapesNativeSocietyPostTests tests/tst_native_society_post.cpp)
        target_include_directories(DreamscapesNativeSocietyPostTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeSocietyPostTests PRIVATE DreamscapesNativeViewApp)
        add_test(NAME Dreamscapes.NativeSocietyPost COMMAND DreamscapesNativeSocietyPostTests)
        add_executable(DreamscapesNativeHelloWorldTests tests/tst_native_hello_world.cpp)
        target_include_directories(DreamscapesNativeHelloWorldTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeHelloWorldTests PRIVATE DreamscapesNativeViewApp)
        add_test(NAME Dreamscapes.NativeHelloWorld COMMAND DreamscapesNativeHelloWorldTests)
        if(NOT CMAKE_CROSSCOMPILING AND APPLE AND NOT IOS AND CMAKE_OBJCXX_COMPILER)
            add_executable(DreamscapesNativeHelloWorldWindowTests tests/tst_native_hello_world_window.cpp)
            target_link_libraries(DreamscapesNativeHelloWorldWindowTests PRIVATE DreamscapesNativeViewApp)
            add_test(NAME Dreamscapes.NativeHelloWorldWindow COMMAND DreamscapesNativeHelloWorldWindowTests)
            set_tests_properties(Dreamscapes.NativeHelloWorldWindow PROPERTIES TIMEOUT 30)
        endif()
        add_executable(DreamscapesNativeBrushWidgetTests tests/tst_native_brush_widget.cpp)
        target_include_directories(DreamscapesNativeBrushWidgetTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}")
        target_link_libraries(DreamscapesNativeBrushWidgetTests PRIVATE DreamscapesNativeViewApp)
        add_test(NAME Dreamscapes.NativeBrushWidget COMMAND DreamscapesNativeBrushWidgetTests)
        add_executable(DreamscapesNativeGenerationReviewWidgetTests tests/tst_native_generation_review_widget.cpp)
        target_include_directories(DreamscapesNativeGenerationReviewWidgetTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeGenerationReviewWidgetTests PRIVATE DreamscapesNativeViewApp)
        add_test(NAME Dreamscapes.NativeGenerationReviewWidget COMMAND DreamscapesNativeGenerationReviewWidgetTests)
        add_executable(DreamscapesNativeViewAppTests tests/tst_native_view_app.cpp)
        target_include_directories(DreamscapesNativeViewAppTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}")
        target_compile_definitions(DreamscapesNativeViewAppTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
        target_link_libraries(DreamscapesNativeViewAppTests PRIVATE DreamscapesNativeViewApp iiVisualCodec::Image)
        add_test(NAME Dreamscapes.NativeViewApp COMMAND DreamscapesNativeViewAppTests)
    endif()
    add_test(NAME Dreamscapes.RemakeFigmaInventory COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_remake_figma_inventory.py")
    add_executable(DreamscapesNativeHomeLandingTests tests/tst_native_home_landing.cpp)
    target_link_libraries(DreamscapesNativeHomeLandingTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeHomeLanding COMMAND DreamscapesNativeHomeLandingTests
        "${CMAKE_CURRENT_SOURCE_DIR}/resources/Appicon/generated/android/res/mipmap-mdpi/ic_launcher.png")
    add_executable(DreamscapesNativeHomeLocalDraftTests tests/tst_native_home_local_draft.cpp)
    target_link_libraries(DreamscapesNativeHomeLocalDraftTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeHomeLocalDraft COMMAND DreamscapesNativeHomeLocalDraftTests)
    add_executable(DreamscapesNativeLaunchLicenseTests tests/tst_native_launch_license.cpp)
    target_link_libraries(DreamscapesNativeLaunchLicenseTests PRIVATE DreamscapesNativeViewApp)
    target_compile_definitions(DreamscapesNativeLaunchLicenseTests PRIVATE
        DREAMSCAPES_TEST_EXPECT_LICENSE_VERIFICATION=1)
    add_test(NAME Dreamscapes.NativeLaunchLicense COMMAND DreamscapesNativeLaunchLicenseTests)
    # License-policy fixtures need no views or application shell. Compile the
    # production policy sources directly so their clock/storage contracts can
    # be checked even while unrelated UI work is in progress.
    add_executable(DreamscapesNativeLicensePolicyTests tests/tst_native_license_policy.cpp
        App/Dreamscapes/Native/NativeLaunchLicense.cpp
        App/Dreamscapes/Native/NativePaidLicense.cpp
        App/Dreamscapes/Native/NativeTrialLicense.cpp)
    target_compile_features(DreamscapesNativeLicensePolicyTests PRIVATE cxx_std_23)
    target_include_directories(DreamscapesNativeLicensePolicyTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/App")
    target_link_libraries(DreamscapesNativeLicensePolicyTests PRIVATE
        iiSDKCore::Runtime iiNetwork::iiNetwork iiAccountManager::Native iiLicenseManager::Trial OpenSSL::Crypto)
    add_test(NAME Dreamscapes.NativeLicensePolicy COMMAND DreamscapesNativeLicensePolicyTests)
    add_executable(DreamscapesNativeLicenseShellTests tests/tst_native_license_shell.cpp)
    target_include_directories(DreamscapesNativeLicenseShellTests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(DreamscapesNativeLicenseShellTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeLicenseShell COMMAND DreamscapesNativeLicenseShellTests)
    add_executable(DreamscapesNativeGenerationWorkspaceTests tests/tst_native_generation_workspace.cpp)
    target_link_libraries(DreamscapesNativeGenerationWorkspaceTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeGenerationWorkspace COMMAND DreamscapesNativeGenerationWorkspaceTests)
    add_executable(DreamscapesNativeRemakeGenerationTests tests/tst_native_remake_generation.cpp)
    target_include_directories(DreamscapesNativeRemakeGenerationTests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    if(DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR AND EXISTS "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}/iiGUI/WidgetState.h")
        target_include_directories(DreamscapesNativeRemakeGenerationTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_compile_definitions(DreamscapesNativeRemakeGenerationTests PRIVATE DREAMSCAPES_HAVE_IIGUI_WIDGET_STATE=1)
    endif()
    target_link_libraries(DreamscapesNativeRemakeGenerationTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeRemakeGeneration COMMAND DreamscapesNativeRemakeGenerationTests)
    add_executable(DreamscapesNativeDocumentSessionTests tests/tst_native_document_session.cpp)
    target_link_libraries(DreamscapesNativeDocumentSessionTests PRIVATE DreamscapesNativeViewApp iiSharedCanvas::Native)
    add_test(NAME Dreamscapes.NativeDocumentSession COMMAND DreamscapesNativeDocumentSessionTests)
    add_executable(DreamscapesRemakeArtboardSessionTests tests/tst_remake_artboard_session.cpp)
    target_link_libraries(DreamscapesRemakeArtboardSessionTests PRIVATE DreamscapesNativeViewApp iiSharedCanvas::Native)
    add_test(NAME Dreamscapes.RemakeArtboardSession COMMAND DreamscapesRemakeArtboardSessionTests)
    add_executable(DreamscapesNativeRemakePropertiesTests tests/tst_native_remake_properties.cpp)
    if(DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR AND EXISTS "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}/iiGUI/WidgetState.h")
        target_include_directories(DreamscapesNativeRemakePropertiesTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_compile_definitions(DreamscapesNativeRemakePropertiesTests PRIVATE DREAMSCAPES_HAVE_IIGUI_WIDGET_STATE=1)
    endif()
    target_link_libraries(DreamscapesNativeRemakePropertiesTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeRemakeProperties COMMAND DreamscapesNativeRemakePropertiesTests)
    add_executable(DreamscapesArtboardExportTests tests/tst_native_artboard_export.cpp)
    target_link_libraries(DreamscapesArtboardExportTests PRIVATE DreamscapesNativeViewApp iiSharedCanvas::Native iiVisualCodec::Image)
    add_test(NAME Dreamscapes.ArtboardExport COMMAND DreamscapesArtboardExportTests)
    if(DREAMSCAPES_VIDEO_EXPORT)
        add_executable(DreamscapesArtboardVideoExportTests tests/tst_native_artboard_video_export.cpp)
        target_link_libraries(DreamscapesArtboardVideoExportTests PRIVATE DreamscapesNativeViewApp iiVisualCodec::Video)
        add_test(NAME Dreamscapes.ArtboardVideoExport COMMAND DreamscapesArtboardVideoExportTests)
    endif()
    if(DREAMSCAPES_VIDEO_IMPORT AND DREAMSCAPES_VIDEO_EXPORT)
        add_executable(DreamscapesReviewVideoAudioTests tests/tst_review_video_audio.cpp)
        target_link_libraries(DreamscapesReviewVideoAudioTests PRIVATE DreamscapesNativeViewApp iiVisualCodec::Video)
        add_test(NAME Dreamscapes.ReviewVideoAudio COMMAND DreamscapesReviewVideoAudioTests)
        add_executable(DreamscapesLongDocumentMediaTests tests/tst_long_document_media.cpp)
        target_compile_definitions(DreamscapesLongDocumentMediaTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
        target_link_libraries(DreamscapesLongDocumentMediaTests PRIVATE DreamscapesNativeViewApp iiVisualCodec::Video iiVisualCodec::Image iiJson::iiJson)
        add_test(NAME Dreamscapes.LongDocumentMedia COMMAND DreamscapesLongDocumentMediaTests)
        set_tests_properties(Dreamscapes.LongDocumentMedia PROPERTIES TIMEOUT 300)
        add_executable(DreamscapesReviewVideoPlaybackTests tests/tst_review_video_playback.cpp)
        target_compile_definitions(DreamscapesReviewVideoPlaybackTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
        target_link_libraries(DreamscapesReviewVideoPlaybackTests PRIVATE DreamscapesNativeViewApp iiVisualCodec::Video)
        add_test(NAME Dreamscapes.ReviewVideoPlayback COMMAND DreamscapesReviewVideoPlaybackTests)
        add_executable(DreamscapesDefaultGeneratedVideoTests tests/tst_default_generated_video.cpp)
        target_compile_definitions(DreamscapesDefaultGeneratedVideoTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
        target_link_libraries(DreamscapesDefaultGeneratedVideoTests PRIVATE DreamscapesNativeViewApp iiVisualCodec::Video)
        add_test(NAME Dreamscapes.DefaultGeneratedVideo COMMAND DreamscapesDefaultGeneratedVideoTests)
        add_executable(DreamscapesNativeGeneratedVideoTests tests/tst_native_generated_video.cpp)
        target_include_directories(DreamscapesNativeGeneratedVideoTests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
        target_compile_definitions(DreamscapesNativeGeneratedVideoTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
        if(DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR AND EXISTS "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}/iiGUI/WidgetState.h")
            target_include_directories(DreamscapesNativeGeneratedVideoTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
            target_compile_definitions(DreamscapesNativeGeneratedVideoTests PRIVATE DREAMSCAPES_HAVE_IIGUI_WIDGET_STATE=1)
        endif()
        target_link_libraries(DreamscapesNativeGeneratedVideoTests PRIVATE DreamscapesNativeViewApp iiVisualCodec::Video)
        add_test(NAME Dreamscapes.NativeGeneratedVideo COMMAND DreamscapesNativeGeneratedVideoTests)
        if(DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR AND EXISTS "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}/iiGUI/WidgetState.h")
            add_executable(DreamscapesGenerationEditorFlowTests tests/tst_generation_editor_flow.cpp)
            target_include_directories(DreamscapesGenerationEditorFlowTests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
            target_compile_definitions(DreamscapesGenerationEditorFlowTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
            target_link_libraries(DreamscapesGenerationEditorFlowTests PRIVATE DreamscapesNativeViewApp iiVisualCodec::Video)
            add_test(NAME Dreamscapes.GenerationEditorFlow COMMAND DreamscapesGenerationEditorFlowTests)
            add_executable(DreamscapesRemakeVideoReviewTests tests/tst_remake_video_review.cpp)
            target_include_directories(DreamscapesRemakeVideoReviewTests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
            target_compile_definitions(DreamscapesRemakeVideoReviewTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
            target_link_libraries(DreamscapesRemakeVideoReviewTests PRIVATE DreamscapesNativeViewApp iiVisualCodec::Video)
            add_test(NAME Dreamscapes.RemakeVideoReview COMMAND DreamscapesRemakeVideoReviewTests)
        endif()
    endif()
    add_executable(DreamscapesArtboardExportServiceTests tests/tst_native_artboard_export_service.cpp)
    target_link_libraries(DreamscapesArtboardExportServiceTests PRIVATE DreamscapesNativeViewApp iiSharedCanvas::Native iiVisualCodec::Image)
    target_compile_definitions(DreamscapesArtboardExportServiceTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources"
        DREAMSCAPES_VIDEO_EXPORT=$<BOOL:${DREAMSCAPES_VIDEO_EXPORT}>)
    add_test(NAME Dreamscapes.ArtboardExportService COMMAND DreamscapesArtboardExportServiceTests)
    if(DREAMSCAPES_NATIVE_EXPORT_AGENT)
        add_executable(DreamscapesNativeExportAgentTests tests/tst_native_export_agent.cpp)
        target_compile_definitions(DreamscapesNativeExportAgentTests PRIVATE
            DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources"
            DREAMSCAPES_VIDEO_EXPORT=$<BOOL:${DREAMSCAPES_VIDEO_EXPORT}>)
        target_link_libraries(DreamscapesNativeExportAgentTests PRIVATE DreamscapesNativeViewApp iiVisualCodec::Image iiJson::iiJson
            iiAgentApplicationInterface::iiAgentApplicationInterface)
        if(DREAMSCAPES_VIDEO_EXPORT)
            target_link_libraries(DreamscapesNativeExportAgentTests PRIVATE iiVisualCodec::Video)
        endif()
        add_test(NAME Dreamscapes.NativeExportAgent COMMAND DreamscapesNativeExportAgentTests)
        add_test(NAME Dreamscapes.ExportPythonClient COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_export_python_client.py" "${_dreamscapes_export_python}")
    endif()
    add_executable(DreamscapesNativeCanvasFilesTests tests/tst_native_canvas_files.cpp)
    target_compile_definitions(DreamscapesNativeCanvasFilesTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    target_link_libraries(DreamscapesNativeCanvasFilesTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeCanvasFiles COMMAND DreamscapesNativeCanvasFilesTests)
    if(DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR AND EXISTS "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}/iiGUI/WidgetState.h")
        add_executable(DreamscapesRemakeGaussianBlurTests tests/tst_remake_gaussian_blur.cpp)
        target_include_directories(DreamscapesRemakeGaussianBlurTests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesRemakeGaussianBlurTests PRIVATE DreamscapesNativeViewApp)
        add_test(NAME Dreamscapes.RemakeGaussianBlur COMMAND DreamscapesRemakeGaussianBlurTests)
    endif()
    add_executable(DreamscapesNativeCanvasFileModelTests tests/tst_native_canvas_file_model.cpp)
    target_include_directories(DreamscapesNativeCanvasFileModelTests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_compile_definitions(DreamscapesNativeCanvasFileModelTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    target_link_libraries(DreamscapesNativeCanvasFileModelTests PRIVATE DreamscapesNativeViewApp iiVisualCodec::Image)
    add_test(NAME Dreamscapes.NativeCanvasFileModel COMMAND DreamscapesNativeCanvasFileModelTests)
    add_executable(DreamscapesNativeReviewFileSaveTests tests/tst_native_review_file_save.cpp)
    target_compile_definitions(DreamscapesNativeReviewFileSaveTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    target_link_libraries(DreamscapesNativeReviewFileSaveTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeReviewFileSave COMMAND DreamscapesNativeReviewFileSaveTests)
    add_executable(DreamscapesNativeEditorFrameTests tests/tst_native_editor_frame.cpp)
    target_link_libraries(DreamscapesNativeEditorFrameTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeEditorFrame COMMAND DreamscapesNativeEditorFrameTests)
    add_executable(DreamscapesNativeHistogramTests tests/tst_native_histogram.cpp)
    target_link_libraries(DreamscapesNativeHistogramTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeHistogram COMMAND DreamscapesNativeHistogramTests)
    add_executable(DreamscapesNativeShapeToolTests tests/tst_native_shape_tool.cpp)
    target_include_directories(DreamscapesNativeShapeToolTests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_compile_definitions(DreamscapesNativeShapeToolTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    target_link_libraries(DreamscapesNativeShapeToolTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeShapeTool COMMAND DreamscapesNativeShapeToolTests)
    add_executable(DreamscapesNativeTextToolTests tests/tst_native_text_tool.cpp)
    target_include_directories(DreamscapesNativeTextToolTests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_compile_definitions(DreamscapesNativeTextToolTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    target_link_libraries(DreamscapesNativeTextToolTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeTextTool COMMAND DreamscapesNativeTextToolTests)
    add_executable(DreamscapesNativeSelectionToolTests tests/tst_native_selection_tool.cpp)
    target_link_libraries(DreamscapesNativeSelectionToolTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeSelectionTool COMMAND DreamscapesNativeSelectionToolTests)
    add_executable(DreamscapesNativeMaskLassoTests tests/tst_native_mask_lasso.cpp)
    target_compile_definitions(DreamscapesNativeMaskLassoTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    target_link_libraries(DreamscapesNativeMaskLassoTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeMaskLasso COMMAND DreamscapesNativeMaskLassoTests)
    add_executable(DreamscapesNativeLayerPanelTests tests/tst_native_layer_panel.cpp)
    target_link_libraries(DreamscapesNativeLayerPanelTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeLayerPanel COMMAND DreamscapesNativeLayerPanelTests)
    add_executable(DreamscapesNativeElementsPanelTests tests/tst_native_elements_panel.cpp)
    target_compile_definitions(DreamscapesNativeElementsPanelTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    target_link_libraries(DreamscapesNativeElementsPanelTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeElementsPanel COMMAND DreamscapesNativeElementsPanelTests)
    add_executable(DreamscapesNativeMaskPanelTests tests/tst_native_mask_panel.cpp)
    target_compile_definitions(DreamscapesNativeMaskPanelTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    target_link_libraries(DreamscapesNativeMaskPanelTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeMaskPanel COMMAND DreamscapesNativeMaskPanelTests)
    add_executable(DreamscapesNativeBackgroundColorTests tests/tst_native_background_color.cpp)
    target_link_libraries(DreamscapesNativeBackgroundColorTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeBackgroundColor COMMAND DreamscapesNativeBackgroundColorTests)
    add_executable(DreamscapesNativeLightAdjustmentTests tests/tst_native_light_adjustment.cpp)
    target_link_libraries(DreamscapesNativeLightAdjustmentTests PRIVATE DreamscapesNativeViewApp iiGraphicAdjust::iiGraphicAdjust)
    add_test(NAME Dreamscapes.NativeLightAdjustment COMMAND DreamscapesNativeLightAdjustmentTests)
    add_executable(DreamscapesNativeBrushStrokeTests tests/tst_native_brush_stroke.cpp)
    target_link_libraries(DreamscapesNativeBrushStrokeTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeBrushStroke COMMAND DreamscapesNativeBrushStrokeTests)
    add_executable(DreamscapesNativeBrushQueueTests tests/tst_native_brush_queue.cpp)
    target_link_libraries(DreamscapesNativeBrushQueueTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeBrushQueue COMMAND DreamscapesNativeBrushQueueTests)
    add_executable(DreamscapesNativeBrushToolTests tests/tst_native_brush_tool.cpp)
    target_link_libraries(DreamscapesNativeBrushToolTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeBrushTool COMMAND DreamscapesNativeBrushToolTests)
    add_executable(DreamscapesNativeLightPanelTests tests/tst_native_light_panel.cpp)
    target_link_libraries(DreamscapesNativeLightPanelTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeLightPanel COMMAND DreamscapesNativeLightPanelTests)
    add_executable(DreamscapesNativeBackgroundPanelTests tests/tst_native_background_panel.cpp)
    target_compile_definitions(DreamscapesNativeBackgroundPanelTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    target_link_libraries(DreamscapesNativeBackgroundPanelTests PRIVATE DreamscapesNativeViewApp iiVisualCodec::Image)
    add_test(NAME Dreamscapes.NativeBackgroundPanel COMMAND DreamscapesNativeBackgroundPanelTests)
    add_executable(DreamscapesNativeAudioTrackTests tests/tst_native_audio_track.cpp)
    target_link_libraries(DreamscapesNativeAudioTrackTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeAudioTrack COMMAND DreamscapesNativeAudioTrackTests)
    add_executable(DreamscapesNativeAudioPanelTests tests/tst_native_audio_panel.cpp)
    target_compile_definitions(DreamscapesNativeAudioPanelTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    target_link_libraries(DreamscapesNativeAudioPanelTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeAudioPanel COMMAND DreamscapesNativeAudioPanelTests)
    add_executable(DreamscapesNativeAudioShellTests tests/tst_native_audio_shell.cpp)
    target_include_directories(DreamscapesNativeAudioShellTests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_compile_definitions(DreamscapesNativeAudioShellTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    target_link_libraries(DreamscapesNativeAudioShellTests PRIVATE DreamscapesNativeViewApp iiVisualCodec::Image)
    add_test(NAME Dreamscapes.NativeAudioShell COMMAND DreamscapesNativeAudioShellTests)
    if(DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR AND EXISTS "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}/iiGUI/WidgetState.h")
        add_executable(DreamscapesNativeLightPanelWidgetTests tests/tst_native_light_panel_widget.cpp)
        target_include_directories(DreamscapesNativeLightPanelWidgetTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}")
        target_link_libraries(DreamscapesNativeLightPanelWidgetTests PRIVATE DreamscapesNativeViewApp)
        add_test(NAME Dreamscapes.NativeLightPanelWidget COMMAND DreamscapesNativeLightPanelWidgetTests)
        add_executable(DreamscapesNativeBackgroundPanelWidgetTests tests/tst_native_background_panel_widget.cpp)
        target_include_directories(DreamscapesNativeBackgroundPanelWidgetTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeBackgroundPanelWidgetTests PRIVATE DreamscapesNativeViewApp)
        add_test(NAME Dreamscapes.NativeBackgroundPanelWidget COMMAND DreamscapesNativeBackgroundPanelWidgetTests)
        add_executable(DreamscapesNativeAudioPanelWidgetTests tests/tst_native_audio_panel_widget.cpp)
        target_include_directories(DreamscapesNativeAudioPanelWidgetTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_link_libraries(DreamscapesNativeAudioPanelWidgetTests PRIVATE DreamscapesNativeViewApp)
        add_test(NAME Dreamscapes.NativeAudioPanelWidget COMMAND DreamscapesNativeAudioPanelWidgetTests)
    endif()
    add_executable(DreamscapesNativeCanvasPanelTests tests/tst_native_canvas_panel.cpp)
    target_link_libraries(DreamscapesNativeCanvasPanelTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeCanvasPanel COMMAND DreamscapesNativeCanvasPanelTests)
    add_executable(DreamscapesNativeFilePanelTests tests/tst_native_file_panel.cpp)
    target_compile_definitions(DreamscapesNativeFilePanelTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    target_link_libraries(DreamscapesNativeFilePanelTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeFilePanel COMMAND DreamscapesNativeFilePanelTests)
    add_executable(DreamscapesNativeTimelinePlaybackTests tests/tst_native_timeline_playback.cpp)
    target_link_libraries(DreamscapesNativeTimelinePlaybackTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeTimelinePlayback COMMAND DreamscapesNativeTimelinePlaybackTests)
    add_executable(DreamscapesNativeTimelinePanelTests tests/tst_native_timeline_panel.cpp)
    target_link_libraries(DreamscapesNativeTimelinePanelTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeTimelinePanel COMMAND DreamscapesNativeTimelinePanelTests)
    add_executable(DreamscapesNativeTimelineAudioTests tests/tst_native_timeline_audio.cpp)
    target_link_libraries(DreamscapesNativeTimelineAudioTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeTimelineAudio COMMAND DreamscapesNativeTimelineAudioTests)
    add_executable(DreamscapesNativeStorageWorkspaceTests tests/tst_native_storage_workspace.cpp)
    target_link_libraries(DreamscapesNativeStorageWorkspaceTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeStorageWorkspace COMMAND DreamscapesNativeStorageWorkspaceTests)
    add_executable(DreamscapesNativeSocietyStorageTests tests/tst_native_society_storage.cpp)
    target_compile_definitions(DreamscapesNativeSocietyStorageTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    target_link_libraries(DreamscapesNativeSocietyStorageTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeSocietyStorage COMMAND DreamscapesNativeSocietyStorageTests)
    if(UNIX AND NOT IOS AND NOT ANDROID AND NOT EMSCRIPTEN AND NOT CMAKE_CROSSCOMPILING)
        add_executable(DreamscapesNativeSocietyDaemonTests tests/tst_native_society_daemon.cpp)
        target_link_libraries(DreamscapesNativeSocietyDaemonTests PRIVATE DreamscapesNativeViewApp DreamscapesNativeSocietyDaemon)
        add_test(NAME Dreamscapes.NativeSocietyDaemon COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_society_daemon.py"
            "$<TARGET_FILE:DreamscapesNativeSocietyDaemonTests>" "${CMAKE_CURRENT_SOURCE_DIR}/resources")
        set_tests_properties(Dreamscapes.NativeSocietyDaemon PROPERTIES TIMEOUT 45)
    endif()
    add_executable(DreamscapesNativeSocietyHistoryTests tests/tst_native_society_history.cpp)
    target_compile_definitions(DreamscapesNativeSocietyHistoryTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    target_link_libraries(DreamscapesNativeSocietyHistoryTests PRIVATE DreamscapesNativeViewApp)
    if(TARGET DreamscapesNativeFileImages)
        target_link_libraries(DreamscapesNativeSocietyHistoryTests PRIVATE DreamscapesNativeFileImages)
        target_compile_definitions(DreamscapesNativeSocietyHistoryTests PRIVATE DREAMSCAPES_HISTORY_IMAGE_TEST=1)
    endif()
    add_test(NAME Dreamscapes.NativeSocietyHistory COMMAND DreamscapesNativeSocietyHistoryTests)
    # Keep catalogue tests independent of the LVUI window and all unrelated
    # view libraries; the app and this test compile the same storage sources.
    add_executable(DreamscapesNativeSocietyModelsTests tests/tst_native_society_models.cpp
        App/Dreamscapes/Native/NativeSocietyModels.cpp App/Dreamscapes/Native/NativeSocietyStorage.cpp)
    target_compile_definitions(DreamscapesNativeSocietyModelsTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    target_include_directories(DreamscapesNativeSocietyModelsTests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/App" "${DREAMSCAPES_IILD_INCLUDE_DIR}")
    target_link_libraries(DreamscapesNativeSocietyModelsTests PRIVATE iiLocalDiffusion::ModelPackaging
        iiFileProvider::Objects iiSocietyContainer::FileTree iiSocietyHelper::Monitoring
        iiSDKCore::Runtime iiJson::iiJson iiJson::CoreValue)
    add_test(NAME Dreamscapes.NativeSocietyModels COMMAND DreamscapesNativeSocietyModelsTests)
    add_executable(DreamscapesNativeSocietyGenerationTests tests/tst_native_society_generation.cpp)
    target_compile_definitions(DreamscapesNativeSocietyGenerationTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    target_link_libraries(DreamscapesNativeSocietyGenerationTests PRIVATE DreamscapesNativeViewApp iiVisualCodec::Image OpenSSL::Crypto)
    add_test(NAME Dreamscapes.NativeSocietyGeneration COMMAND DreamscapesNativeSocietyGenerationTests)
    add_executable(DreamscapesNativeSocietyVideoGenerationTests tests/tst_native_society_video_generation.cpp)
    target_compile_definitions(DreamscapesNativeSocietyVideoGenerationTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    # The video fixture includes the SDK's packaging API directly; it must not
    # depend on an ambient CPATH or the application's private dependencies.
    target_link_libraries(DreamscapesNativeSocietyVideoGenerationTests PRIVATE
        DreamscapesNativeViewApp iiLocalDiffusion::ModelPackaging OpenSSL::Crypto)
    add_test(NAME Dreamscapes.NativeSocietyVideoGeneration COMMAND DreamscapesNativeSocietyVideoGenerationTests)
    add_executable(DreamscapesNativeGenerationRuntimeTests tests/tst_native_generation_runtime.cpp)
    target_compile_definitions(DreamscapesNativeGenerationRuntimeTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    target_link_libraries(DreamscapesNativeGenerationRuntimeTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeGenerationRuntime COMMAND DreamscapesNativeGenerationRuntimeTests)
    add_executable(DreamscapesNativeSocietyStorageModelTests tests/tst_native_society_storage_model.cpp)
    target_include_directories(DreamscapesNativeSocietyStorageModelTests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_compile_definitions(DreamscapesNativeSocietyStorageModelTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    target_link_libraries(DreamscapesNativeSocietyStorageModelTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeSocietyStorageModel COMMAND DreamscapesNativeSocietyStorageModelTests)
    add_executable(DreamscapesNativePreferencesWorkspaceTests tests/tst_native_preferences_workspace.cpp)
    target_link_libraries(DreamscapesNativePreferencesWorkspaceTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativePreferencesWorkspace COMMAND DreamscapesNativePreferencesWorkspaceTests)
    add_executable(DreamscapesNativeGenerationPreferencesTests tests/tst_native_generation_preferences.cpp)
    target_include_directories(DreamscapesNativeGenerationPreferencesTests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_compile_definitions(DreamscapesNativeGenerationPreferencesTests PRIVATE DREAMSCAPES_TEST_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    target_link_libraries(DreamscapesNativeGenerationPreferencesTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeGenerationPreferences COMMAND DreamscapesNativeGenerationPreferencesTests)
    add_executable(DreamscapesNativeCanvasWorkspaceTests tests/tst_native_canvas_workspace.cpp)
    target_include_directories(DreamscapesNativeCanvasWorkspaceTests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    if(DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR AND EXISTS "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}/iiGUI/WidgetState.h")
        target_include_directories(DreamscapesNativeCanvasWorkspaceTests PRIVATE "${DREAMSCAPES_IIGUI_TEST_INCLUDE_DIR}")
        target_compile_definitions(DreamscapesNativeCanvasWorkspaceTests PRIVATE DREAMSCAPES_CANVAS_WIDGET_TEST=1)
    endif()
    target_link_libraries(DreamscapesNativeCanvasWorkspaceTests PRIVATE DreamscapesNativeViewApp)
    add_test(NAME Dreamscapes.NativeCanvasWorkspace COMMAND DreamscapesNativeCanvasWorkspaceTests)
endif()

if(APPLE AND NOT IOS AND BUILD_TESTING AND DREAMSCAPES_MACOS_RUNTIME_SNAPSHOT)
    # Exercise the same frozen library closure shipped in the product. Shared
    # SDKs elsewhere on the developer machine may carry an incompatible ABI.
    get_property(_dreamscapes_test_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
    foreach(_dreamscapes_test_target IN LISTS _dreamscapes_test_targets)
        get_target_property(_dreamscapes_test_type ${_dreamscapes_test_target} TYPE)
        if(_dreamscapes_test_type STREQUAL "EXECUTABLE" AND _dreamscapes_test_target MATCHES "Tests$")
            set_property(TARGET ${_dreamscapes_test_target} APPEND PROPERTY BUILD_RPATH
                "$<TARGET_BUNDLE_DIR:Dreamscapes>/Contents/Frameworks")
            add_dependencies(${_dreamscapes_test_target} Dreamscapes)
        endif()
    endforeach()
endif()
