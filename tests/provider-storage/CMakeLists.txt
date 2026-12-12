cmake_minimum_required(VERSION 3.31)
project(DreamscapesProviderStorage LANGUAGES CXX)
include(CTest)
find_package(Qt6 6.8.3 EXACT REQUIRED COMPONENTS Core Concurrent Gui Qml Quick Widgets Test)
find_package(iiFileProviderCoreIO CONFIG REQUIRED)
find_package(iiSocialPublish CONFIG REQUIRED)
find_package(iiSharedCanvas CONFIG REQUIRED)
find_package(iiSocietyHelper CONFIG REQUIRED)
set(CMAKE_AUTOMOC ON)
get_filename_component(_product "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)

add_executable(DreamscapesProviderReportStorage report_storage.cpp)
target_compile_features(DreamscapesProviderReportStorage PRIVATE cxx_std_23)
target_include_directories(DreamscapesProviderReportStorage PRIVATE "${_product}/src")
target_link_libraries(DreamscapesProviderReportStorage PRIVATE iiFileProvider::CoreIO Qt6::Core)
target_compile_definitions(DreamscapesProviderReportStorage PRIVATE DREAMSCAPES_TEST_DIRECTORY="${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME Dreamscapes.ProviderReportStorage COMMAND DreamscapesProviderReportStorage)

add_executable(DreamscapesProviderReviewExport
    ../tst_reviewexport.cpp
    "${_product}/src/App/Views/Result/GenerationReviewExport.cpp"
    "${_product}/src/App/Views/Result/GenerationReviewExport.h")
target_compile_features(DreamscapesProviderReviewExport PRIVATE cxx_std_23)
target_include_directories(DreamscapesProviderReviewExport PRIVATE "${_product}/src")
target_link_libraries(DreamscapesProviderReviewExport PRIVATE iiFileProvider::CoreIO
    iiSocietyHelper::iiSocietyHelper Qt6::Core Qt6::Concurrent Qt6::Test)
target_compile_definitions(DreamscapesProviderReviewExport PRIVATE DREAMSCAPES_TEST_DIRECTORY="${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME Dreamscapes.ProviderReviewExport COMMAND DreamscapesProviderReviewExport)
set_tests_properties(Dreamscapes.ProviderReportStorage Dreamscapes.ProviderReviewExport PROPERTIES TIMEOUT 60)

# Compile the changed GUI adapter against the installed SDK contracts; the
# focused runtime tests above exercise persistence and injected media export.
add_library(DreamscapesProviderPublishReview OBJECT "${_product}/src/App/Publishing/PublishReview.cpp")
target_compile_features(DreamscapesProviderPublishReview PRIVATE cxx_std_23)
target_include_directories(DreamscapesProviderPublishReview PRIVATE "${_product}/src")
target_link_libraries(DreamscapesProviderPublishReview PRIVATE iiFileProvider::CoreIO
    iiSocialPublish::iiSocialPublish iiSharedCanvas::iiSharedCanvas iiSocietyHelper::iiSocietyHelper Qt6::Core Qt6::Concurrent
    Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Widgets)
