cmake_minimum_required(VERSION 3.31)
project(DreamscapesProviderStorage LANGUAGES CXX)
include(CTest)
find_package(Qt6 6.8.3 EXACT REQUIRED COMPONENTS Core Concurrent Test)
find_package(iiFileProviderNative CONFIG REQUIRED)
find_package(iiSocietyHelper CONFIG REQUIRED)
set(CMAKE_AUTOMOC ON)
get_filename_component(_product "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(_fixtures "${_product}/resources/.state/provider-storage-tests")
file(MAKE_DIRECTORY "${_fixtures}")

add_executable(DreamscapesProviderReportStorage report_storage.cpp)
target_compile_features(DreamscapesProviderReportStorage PRIVATE cxx_std_23)
target_include_directories(DreamscapesProviderReportStorage PRIVATE "${_product}/App")
target_link_libraries(DreamscapesProviderReportStorage PRIVATE iiFileProvider::Native Qt6::Core)
target_compile_definitions(DreamscapesProviderReportStorage PRIVATE DREAMSCAPES_TEST_DIRECTORY="${_fixtures}")
add_test(NAME Dreamscapes.ProviderReportStorage COMMAND DreamscapesProviderReportStorage)

add_executable(DreamscapesProviderReviewExport
    ../tst_reviewexport.cpp
    "${_product}/App/Dreamscapes/Views/Result/GenerationReviewExport.cpp"
    "${_product}/App/Dreamscapes/Views/Result/GenerationReviewExport.h")
target_compile_features(DreamscapesProviderReviewExport PRIVATE cxx_std_23)
target_include_directories(DreamscapesProviderReviewExport PRIVATE "${_product}/App")
target_link_libraries(DreamscapesProviderReviewExport PRIVATE iiFileProvider::Native
    iiSocietyHelper::iiSocietyHelper Qt6::Core Qt6::Concurrent Qt6::Test)
target_compile_definitions(DreamscapesProviderReviewExport PRIVATE DREAMSCAPES_TEST_DIRECTORY="${_fixtures}")
add_test(NAME Dreamscapes.ProviderReviewExport COMMAND DreamscapesProviderReviewExport)
set_tests_properties(Dreamscapes.ProviderReportStorage Dreamscapes.ProviderReviewExport PROPERTIES TIMEOUT 60)

# The removed social-publishing adapter is kept in Git history. The current
# native publishing flow has its own tests and uses provider-owned staging.
