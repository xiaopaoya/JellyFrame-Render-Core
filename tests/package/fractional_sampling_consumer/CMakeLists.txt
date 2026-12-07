cmake_minimum_required(VERSION 3.20)
project(FractionalSamplingConsumer LANGUAGES CXX)

find_package(JellyFrameRenderCore 0.15.0 EXACT CONFIG REQUIRED)
if(NOT JellyFrameRenderCore_ENGINE_ABI STREQUAL "12")
    message(FATAL_ERROR "Fractional sampling requires Core ABI12")
endif()
if(NOT DEFINED EXPECTED_CORE_SOURCE_HASH OR
   NOT JellyFrameRenderCore_SOURCE_HASH STREQUAL EXPECTED_CORE_SOURCE_HASH)
    message(FATAL_ERROR "Installed Core source hash differs from the expected producer")
endif()

file(READ "${JellyFrameRenderCore_PROFILE_FILE}" installed_profile)
string(JSON engine_abi GET "${installed_profile}" engineAbi)
string(JSON package_version GET "${installed_profile}" packageVersion)
string(JSON feature_count LENGTH "${installed_profile}" features)
math(EXPR last_feature "${feature_count} - 1")
foreach(index RANGE ${last_feature})
    string(JSON feature GET "${installed_profile}" features ${index})
    list(APPEND installed_features "${feature}")
endforeach()
set(fractional_sampling_feature_count 0)
foreach(feature IN LISTS installed_features)
    if(feature STREQUAL "paint.fractional-image-sampling")
        math(EXPR fractional_sampling_feature_count
            "${fractional_sampling_feature_count} + 1")
    endif()
endforeach()
if(NOT engine_abi STREQUAL "12" OR NOT package_version STREQUAL "0.15.0" OR
   NOT "paint.fractional-image-sampling" IN_LIST installed_features OR
   NOT fractional_sampling_feature_count EQUAL 1)
    message(FATAL_ERROR "Installed profile omits the ABI12 fractional-image contract")
endif()

add_executable(fractional_sampling_consumer main.cpp)
target_link_libraries(fractional_sampling_consumer PRIVATE JellyFrame::jellyframe_render_core)
target_compile_features(fractional_sampling_consumer PRIVATE cxx_std_17)

add_executable(fractional_sampling_header_consumer header_only.cpp)
target_include_directories(fractional_sampling_header_consumer PRIVATE
    $<TARGET_PROPERTY:JellyFrame::jellyframe_render_core,INTERFACE_INCLUDE_DIRECTORIES>)
target_compile_features(fractional_sampling_header_consumer PRIVATE cxx_std_17)

enable_testing()
add_test(NAME installed_fractional_sampling_contract COMMAND fractional_sampling_consumer)
add_test(NAME installed_fractional_sampling_header_contract COMMAND fractional_sampling_header_consumer)
