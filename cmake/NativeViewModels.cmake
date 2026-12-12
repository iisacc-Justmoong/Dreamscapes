add_library(DreamscapesViewModelsNative STATIC
    App/Dreamscapes/ViewModels/Native/ViewValue.cpp
    App/Dreamscapes/ViewModels/Native/ViewCatalog.cpp
    App/Dreamscapes/ViewModels/Native/VideoTimeline.cpp
    App/Dreamscapes/ViewModels/Native/EditorToolState.cpp
    App/Dreamscapes/ViewModels/Native/GenerationPresentation.cpp
    App/Dreamscapes/ViewModels/Native/GenerationDraft.cpp
    App/Dreamscapes/ViewModels/Native/GraphicDraft.cpp
    App/Dreamscapes/ViewModels/Native/ViewRuntime.cpp
    App/Dreamscapes/ViewModels/Native/ViewProjection.cpp
    App/Dreamscapes/ViewModels/Native/CanvasDraft.cpp
    App/Dreamscapes/Views/Result/NativeReviewQueue.h
    App/Dreamscapes/Views/Result/NativeReviewQueue.cpp
    App/Dreamscapes/Views/Result/NativeReviewSession.h
    App/Dreamscapes/Views/Result/NativeReviewSession.cpp)
set_target_properties(DreamscapesViewModelsNative PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_compile_features(DreamscapesViewModelsNative PUBLIC cxx_std_23)
target_include_directories(DreamscapesViewModelsNative PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/App")
target_link_libraries(DreamscapesViewModelsNative PUBLIC iiSDKCore::Runtime iiJson::CoreValue)
