cmake_minimum_required(VERSION 3.22)
project(BriansOfficeSuite VERSION 4.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(BOS_USE_SYSTEM_BRIANSDB "Compile in the IGDC engine of a BriansDB checkout next to this one" ON)
option(BOS_BUILD_MACOS_BUNDLE "Build native macOS .app bundle on Apple platforms" ON)
option(BOS_BUILD_TESTS "Build the test suite" ON)
option(BOS_STATIC_DEPS "Link OpenSSL and SDL2 statically, for binaries that run on other computers" OFF)
option(BOS_NATIVE_CPU "Tune for this machine's CPU; the binaries may not run elsewhere" OFF)

if(MSVC)
    add_compile_options(/W4 /utf-8 /arch:AVX2 /bigobj)
    add_compile_options(/wd4324) # Padding from alignas is intended
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX)
    add_link_options(/STACK:8388608) # As on Linux and macOS; the default is 1 MB
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
    if(BOS_NATIVE_CPU)
        add_compile_options(-march=native)
    elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
        add_compile_options(-mavx2 -mfma)
    endif()
endif()

configure_file(core/Version.hpp.in "${CMAKE_CURRENT_BINARY_DIR}/generated/Version.hpp" @ONLY)

if(BOS_STATIC_DEPS)
    set(OPENSSL_USE_STATIC_LIBS TRUE)
endif()
find_package(ZLIB)
find_package(OpenSSL)
find_package(SDL2 QUIET)
if(BOS_STATIC_DEPS AND NOT TARGET SDL2::SDL2-static)
    # Homebrew has no static SDL2, so build it
    include(FetchContent)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    set(SDL2_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
    FetchContent_Declare(sdl2_static
        URL https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-2.32.10.tar.gz
        URL_HASH SHA256=5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165)
    FetchContent_MakeAvailable(sdl2_static)
    set(SDL2_FOUND TRUE)
    set(SDL2_INCLUDE_DIRS "")
endif()
find_package(Threads REQUIRED)
if(NOT ZLIB_FOUND)
    message(WARNING "zlib not found: most .docx and .xlsx files cannot be opened")
endif()
if(NOT OpenSSL_FOUND)
    message(WARNING "OpenSSL not found: no mail over TLS and no encrypted mail stores")
endif()
if(NOT SDL2_FOUND)
    message(WARNING "SDL2 not found: BriansOfficeSuite is built without its window (install SDL2)")
endif()

# BriansDB's IGDC engine (github.com/bcroner/BriansDB), if it is checked out next to this repository
set(BRIANSDB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../BriansDB" CACHE PATH "Path to BriansDB")
if(BOS_USE_SYSTEM_BRIANSDB AND EXISTS "${BRIANSDB_DIR}/src/igdc_engine.cpp" AND EXISTS "${BRIANSDB_DIR}/third_party/libsais/libsais.c")
    add_library(igdc_engine STATIC "${BRIANSDB_DIR}/src/igdc_engine.cpp" "${BRIANSDB_DIR}/third_party/libsais/libsais.c")
    target_include_directories(igdc_engine SYSTEM PUBLIC "${BRIANSDB_DIR}/include" PRIVATE "${BRIANSDB_DIR}/third_party/libsais")
    target_link_libraries(igdc_engine PUBLIC Threads::Threads)
    if(NOT MSVC)
        target_compile_options(igdc_engine PRIVATE -w)
    endif()
    message(STATUS "IGDC engine: ${BRIANSDB_DIR}")
else()
    message(STATUS "IGDC engine: not included (no BriansDB checkout at ${BRIANSDB_DIR})")
endif()

add_library(bos_core STATIC core/IGDCCodecBridge.cpp core/CryptoBox.cpp core/EnglishWords.cpp)
target_include_directories(bos_core PUBLIC core "${CMAKE_CURRENT_BINARY_DIR}/generated")
if(ZLIB_FOUND)
    target_link_libraries(bos_core PUBLIC ZLIB::ZLIB)
    target_compile_definitions(bos_core PUBLIC BOS_HAS_ZLIB=1)
endif()
if(OpenSSL_FOUND)
    target_link_libraries(bos_core PUBLIC OpenSSL::SSL OpenSSL::Crypto)
    target_compile_definitions(bos_core PUBLIC BOS_HAS_OPENSSL=1)
endif()
if(TARGET igdc_engine)
    target_link_libraries(bos_core PRIVATE igdc_engine)
    target_compile_definitions(bos_core PRIVATE BOS_HAS_IGDC=1)
endif()

add_library(bos_word STATIC modules/BriansWord/WordEngine.cpp)
target_include_directories(bos_word PUBLIC modules/BriansWord)
target_link_libraries(bos_word PUBLIC bos_core)

add_library(bos_sheets STATIC modules/BriansSheets/FormulaEngine.cpp)
target_include_directories(bos_sheets PUBLIC modules/BriansSheets)
target_link_libraries(bos_sheets PUBLIC bos_core)

add_library(bos_slides STATIC modules/BriansSlides/SlideEngine.cpp)
target_include_directories(bos_slides PUBLIC modules/BriansSlides)
target_link_libraries(bos_slides PUBLIC bos_core)

add_library(bos_mail STATIC modules/BriansMail/MailEngine.cpp modules/BriansMail/MimeCodec.cpp modules/BriansMail/MailNetClient.cpp)
target_include_directories(bos_mail PUBLIC modules/BriansMail)
target_link_libraries(bos_mail PUBLIC bos_core)
if(WIN32)
    target_link_libraries(bos_mail PUBLIC ws2_32 crypt32 comdlg32)
endif()

add_library(bos_formats STATIC formats/OpenXml.cpp formats/PDFExporter.cpp)
target_include_directories(bos_formats PUBLIC formats)
target_link_libraries(bos_formats PUBLIC bos_word bos_sheets bos_slides)

add_executable(bos-cli cli/bos_cli.cpp)
target_link_libraries(bos-cli PRIVATE bos_formats bos_mail)

# Workspace shell shared by the app and the tests
add_library(bos_shell INTERFACE)
target_include_directories(bos_shell INTERFACE ui)
target_link_libraries(bos_shell INTERFACE bos_formats bos_mail Threads::Threads)
if(UNIX AND NOT APPLE)
    target_link_libraries(bos_shell INTERFACE rt)
endif()

if(APPLE AND BOS_BUILD_MACOS_BUNDLE)
    find_package(Python3 COMPONENTS Interpreter QUIET)
    set(MACOS_ICON_PATH "${CMAKE_CURRENT_BINARY_DIR}/BriansOfficeSuite.icns")
    if(Python3_FOUND)
        add_custom_command(
            OUTPUT "${MACOS_ICON_PATH}"
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/macos/generate_icns.py" "${MACOS_ICON_PATH}"
            DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/macos/generate_icns.py"
            COMMENT "Generating Retina macOS .icns application icon"
            VERBATIM
        )
        set_source_files_properties("${MACOS_ICON_PATH}" PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
        add_executable(BriansOfficeSuite MACOSX_BUNDLE ui/main.cpp "${MACOS_ICON_PATH}")
        set_target_properties(BriansOfficeSuite PROPERTIES MACOSX_BUNDLE_ICON_FILE "BriansOfficeSuite.icns")
    else()
        add_executable(BriansOfficeSuite MACOSX_BUNDLE ui/main.cpp)
    endif()
    set_target_properties(BriansOfficeSuite PROPERTIES
        MACOSX_BUNDLE_BUNDLE_NAME "BriansOfficeSuite"
        MACOSX_BUNDLE_GUI_IDENTIFIER "dev.brians.BriansOfficeSuite"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/macos/Info.plist.in"
    )
else()
    add_executable(BriansOfficeSuite ui/main.cpp)
endif()
target_link_libraries(BriansOfficeSuite PRIVATE bos_shell)

if(SDL2_FOUND)
    # Dear ImGui is vendored, so the window needs nothing besides SDL2
    if(TARGET SDL2::SDL2-static AND (BOS_STATIC_DEPS OR NOT TARGET SDL2::SDL2))
        set(BOS_SDL2 SDL2::SDL2-static)
    elseif(TARGET SDL2::SDL2)
        set(BOS_SDL2 SDL2::SDL2)
    else()
        set(BOS_SDL2 ${SDL2_LIBRARIES})
    endif()
    file(GLOB IMGUI_SOURCES third_party/imgui/*.cpp)
    add_library(bos_imgui STATIC ${IMGUI_SOURCES})
    target_include_directories(bos_imgui SYSTEM PUBLIC third_party/imgui ${SDL2_INCLUDE_DIRS})
    target_link_libraries(bos_imgui PUBLIC ${BOS_SDL2})
    target_compile_definitions(bos_imgui PUBLIC BOS_HAS_GUI=1 SDL_MAIN_HANDLED)
    if(NOT MSVC)
        target_compile_options(bos_imgui PRIVATE -w)
    endif()
    target_sources(BriansOfficeSuite PRIVATE ui/WorkspaceGui.cpp)
    target_link_libraries(BriansOfficeSuite PRIVATE bos_imgui)
endif()

if(BOS_BUILD_TESTS)
    enable_testing()
    add_executable(bos_tests
        tests/test_main.cpp tests/test_formulas.cpp tests/test_storage.cpp tests/test_formats.cpp tests/test_mail.cpp tests/test_shell.cpp)
    target_link_libraries(bos_tests PRIVATE bos_shell)
    add_test(NAME bos_tests COMMAND bos_tests)
    add_test(NAME app_self_test COMMAND BriansOfficeSuite --headless)
endif()

# Standard CMake install targets for Homebrew / system packaging
install(TARGETS bos-cli RUNTIME DESTINATION bin)
if(APPLE AND BOS_BUILD_MACOS_BUNDLE)
    install(TARGETS BriansOfficeSuite BUNDLE DESTINATION Applications)
else()
    install(TARGETS BriansOfficeSuite RUNTIME DESTINATION bin)
endif()
