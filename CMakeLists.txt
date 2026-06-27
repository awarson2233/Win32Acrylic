cmake_minimum_required(VERSION 3.24)

project(Win32Acrylic VERSION 0.1.0 LANGUAGES CXX)

if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

add_library(Win32AcrylicComposition STATIC
    src/composition_acrylic.cpp
)
add_library(Win32Acrylic::composition ALIAS Win32AcrylicComposition)
add_library(Win32Acrylic::Win32Acrylic ALIAS Win32AcrylicComposition)
set_target_properties(Win32AcrylicComposition PROPERTIES EXPORT_NAME composition)

target_compile_features(Win32AcrylicComposition PUBLIC cxx_std_20)

target_include_directories(Win32AcrylicComposition
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
)

set(WIN32ACRYLIC_WINDOWS_SDK_INCLUDE_ROOT "C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0" CACHE PATH "Windows SDK include root that contains cppwinrt/winrt/base.h")
if(EXISTS "${WIN32ACRYLIC_WINDOWS_SDK_INCLUDE_ROOT}/cppwinrt/winrt/base.h")
    target_include_directories(Win32AcrylicComposition PUBLIC
        "${WIN32ACRYLIC_WINDOWS_SDK_INCLUDE_ROOT}/cppwinrt"
    )
endif()

target_compile_definitions(Win32AcrylicComposition PUBLIC
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _WIN32_WINNT=0x0A00
    NTDDI_VERSION=0x0A000000
)

if(MSVC)
    target_compile_options(Win32AcrylicComposition PRIVATE /W4 /permissive- /Zc:__cplusplus /EHsc)
endif()

target_link_libraries(Win32AcrylicComposition PUBLIC
    windowsapp
    runtimeobject
    dcomp
    d2d1
    d3d11
    dxguid
    shlwapi
)

install(TARGETS Win32AcrylicComposition
    EXPORT Win32AcrylicTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

install(EXPORT Win32AcrylicTargets
    NAMESPACE Win32Acrylic::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Win32Acrylic
)

configure_package_config_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/Win32AcrylicConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/Win32AcrylicConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Win32Acrylic
)

write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/Win32AcrylicConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/Win32AcrylicConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/Win32AcrylicConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Win32Acrylic
)
