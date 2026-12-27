cmake_minimum_required(VERSION 3.22)
project(BriansOfficeSuite VERSION 1.1.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BOS_USE_SYSTEM_BRIANSDB "Link against sibling/installed BriansDB" ON)
option(BOS_BUILD_MACOS_BUNDLE "Build native macOS .app bundle on Apple platforms" ON)

if(MSVC)
    add_compile_options(/W4 /O2 /arch:AVX2)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -O3)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
        add_compile_options(-mavx2 -mfma)
    elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "arm64|aarch64")
        add_compile_options(-mcpu=native)
    endif()
endif()

if(BOS_USE_SYSTEM_BRIANSDB)
    set(BRIANSDB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../BriansDB" CACHE PATH "Path to BriansDB")
    if(EXISTS "${BRIANSDB_DIR}/include")
        include_directories("${BRIANSDB_DIR}/include")
        add_compile_definitions(BOS_HAS_BRIANSDB=1)
    endif()
endif()

find_package(ZLIB QUIET)
find_package(OpenSSL QUIET)
find_package(SDL2 QUIET)
find_package(imgui QUIET)

add_library(bos_core STATIC
    core/DocumentBase.cpp
    core/IGDCCodecBridge.cpp
    core/PDFExporter.cpp
)
target_include_directories(bos_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/core")
if(ZLIB_FOUND)
    target_link_libraries(bos_core PUBLIC ZLIB::ZLIB)
endif()

add_library(bos_word STATIC modules/BriansWord/WordEngine.cpp)
target_include_directories(bos_word PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/modules/BriansWord")
target_link_libraries(bos_word PUBLIC bos_core)

add_library(bos_sheets STATIC modules/BriansSheets/SheetEngine.cpp)
target_include_directories(bos_sheets PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/modules/BriansSheets")
target_link_libraries(bos_sheets PUBLIC bos_core)

add_library(bos_slides STATIC modules/BriansSlides/SlideEngine.cpp)
target_include_directories(bos_slides PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/modules/BriansSlides")
target_link_libraries(bos_slides PUBLIC bos_core)

add_library(bos_mail STATIC modules/BriansMail/MailEngine.cpp)
target_include_directories(bos_mail PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/modules/BriansMail")
target_link_libraries(bos_mail PUBLIC bos_core)
if(OpenSSL_FOUND)
    target_link_libraries(bos_mail PUBLIC OpenSSL::SSL OpenSSL::Crypto)
endif()

add_executable(bos-cli cli/bos_cli.cpp)
target_link_libraries(bos-cli PRIVATE bos_word bos_sheets bos_slides bos_mail)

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
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_BUNDLE_NAME "BriansOfficeSuite"
        MACOSX_BUNDLE_GUI_IDENTIFIER "dev.brians.BriansOfficeSuite"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/macos/Info.plist.in"
    )
else()
    add_executable(BriansOfficeSuite ui/main.cpp)
endif()

target_include_directories(BriansOfficeSuite PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/ui")
target_link_libraries(BriansOfficeSuite PRIVATE bos_word bos_sheets bos_slides bos_mail)

if(SDL2_FOUND)
    target_include_directories(BriansOfficeSuite PRIVATE ${SDL2_INCLUDE_DIRS})
    target_link_libraries(BriansOfficeSuite PRIVATE ${SDL2_LIBRARIES})
endif()

if(imgui_FOUND)
    target_link_libraries(BriansOfficeSuite PRIVATE imgui::imgui)
endif()

# Standard CMake install targets for Homebrew / system packaging
install(TARGETS bos-cli RUNTIME DESTINATION bin)
if(APPLE AND BOS_BUILD_MACOS_BUNDLE)
    install(TARGETS BriansOfficeSuite BUNDLE DESTINATION Applications)
else()
    install(TARGETS BriansOfficeSuite RUNTIME DESTINATION bin)
endif()
