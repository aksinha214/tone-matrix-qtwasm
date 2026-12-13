
cmake_minimum_required(VERSION 3.21)

project(ToneMatrixWasm
    VERSION 1.0
    LANGUAGES CXX
)

# ============================================================
# 1. C++ AND AUTOMATIC QT GENERATION
# ============================================================

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

# ============================================================
# 2. PROJECT DIRECTORY LOCATIONS
# ============================================================

set(TONE_MATRIX_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/ToneMatrix_Assignment"
)

set(CS106_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/CS106/Library"
)

# Check that the expected source directories exist.

if(NOT EXISTS "${TONE_MATRIX_DIR}/Tone Matrix.pro")
    message(FATAL_ERROR
        "Tone Matrix project files were not found."
        " Expected: ${TONE_MATRIX_DIR}"
    )
endif()

if(NOT EXISTS "${CS106_DIR}/Library.pro")
    message(FATAL_ERROR
        "Stanford CS106 Library files were not found."
        " Expected: ${CS106_DIR}"
    )
endif()

if(NOT EXISTS "${CS106_DIR}/graphics/gthread.h")
    message(FATAL_ERROR
        "Stanford graphics/gthread.h is missing."
    )
endif()

if(NOT EXISTS "${TONE_MATRIX_DIR}/res/keyboard.txt")
    message(FATAL_ERROR
        "Tone Matrix res/keyboard.txt is missing."
    )
endif()

# ============================================================
# 3. FIND QT MODULES
# ============================================================

find_package(Qt6 6.12 REQUIRED COMPONENTS
    Core
    Gui
    Widgets
    Network
    Multimedia
)

# ============================================================
# 4. GENERATE STANFORD BUILD HEADER
# ============================================================

set(CS106_GENERATED_DIR
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
)

file(MAKE_DIRECTORY
    "${CS106_GENERATED_DIR}/private"
)

file(WRITE
    "${CS106_GENERATED_DIR}/private/build.h"
    "#ifndef SPL_BUILD_H\n"
    "#define SPL_BUILD_H\n"
    "#define SPL_VERSION \"2025.2\"\n"
    "#define SPL_BUILD_DATE \"WebAssembly\"\n"
    "#define SPL_BUILD_USER \"ToneMatrix_WASM\"\n"
    "#endif\n"
)

# ============================================================
# 5. COLLECT STANFORD CS106 SOURCE FILES
# ============================================================

file(GLOB_RECURSE CS106_SOURCES CONFIGURE_DEPENDS
    "${CS106_DIR}/collections/*.cpp"
    "${CS106_DIR}/console/*.cpp"
    "${CS106_DIR}/graphics/*.cpp"
    "${CS106_DIR}/io/*.cpp"
    "${CS106_DIR}/system/*.cpp"
    "${CS106_DIR}/util/*.cpp"
    "${CS106_DIR}/testing/*.cpp"
    "${CS106_DIR}/private/*.cpp"
)

file(GLOB_RECURSE CS106_HEADERS CONFIGURE_DEPENDS
    "${CS106_DIR}/collections/*.h"
    "${CS106_DIR}/console/*.h"
    "${CS106_DIR}/graphics/*.h"
    "${CS106_DIR}/io/*.h"
    "${CS106_DIR}/system/*.h"
    "${CS106_DIR}/util/*.h"
    "${CS106_DIR}/testing/*.h"
    "${CS106_DIR}/private/*.h"
)

# The Stanford file manually includes Qt-generated MOC files.
# CMake AUTOMOC will generate these files independently.

list(FILTER CS106_SOURCES
    EXCLUDE REGEX "/moc_unity\\.cpp$"
)

# ============================================================
# 6. BUILD STANFORD SUPPORT LIBRARY
# ============================================================

add_library(CS106Support STATIC
    ${CS106_SOURCES}
    ${CS106_HEADERS}
)

target_include_directories(CS106Support PUBLIC
    "${CS106_DIR}"
    "${CS106_GENERATED_DIR}"
    "${CS106_DIR}/collections"
    "${CS106_DIR}/console"
    "${CS106_DIR}/graphics"
    "${CS106_DIR}/io"
    "${CS106_DIR}/system"
    "${CS106_DIR}/util"
    "${CS106_DIR}/testing"
    "${CS106_DIR}/private"
)

target_link_libraries(CS106Support PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    Qt6::Multimedia
)

# ============================================================
# 7. COLLECT TONE MATRIX APPLICATION SOURCE FILES
# ============================================================


file(GLOB_RECURSE TONE_MATRIX_SOURCES CONFIGURE_DEPENDS
    "${TONE_MATRIX_DIR}/*.cpp"
)

file(GLOB_RECURSE TONE_MATRIX_HEADERS CONFIGURE_DEPENDS
    "${TONE_MATRIX_DIR}/*.h"
)

# Exclude old and generated build directories.
# These must never be compiled as application source files.

list(FILTER TONE_MATRIX_SOURCES
    EXCLUDE REGEX "/(build|CMakeFiles|\\.git)/"
)

list(FILTER TONE_MATRIX_HEADERS
    EXCLUDE REGEX "/(build|CMakeFiles|\\.git)/"
)

# Qt AUTOMOC generates its own meta-object source files.
# Do not compile previously generated MOC files manually.

list(FILTER TONE_MATRIX_SOURCES
    EXCLUDE REGEX "/(moc_[^/]+\\.cpp|mocs_compilation\\.cpp)$"
)


# ============================================================
# 8. CREATE WEBASSEMBLY APPLICATION
# ============================================================

qt_add_executable(ToneMatrix
    ${TONE_MATRIX_SOURCES}
    ${TONE_MATRIX_HEADERS}

    "${CS106_DIR}/images.qrc"
)

target_include_directories(ToneMatrix PRIVATE
    "${TONE_MATRIX_DIR}"
    "${TONE_MATRIX_DIR}/GUI"
    "${TONE_MATRIX_DIR}/Demos"
)

target_link_libraries(ToneMatrix PRIVATE
    CS106Support
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    Qt6::Multimedia
)

# ============================================================
# 9. STANFORD MAIN FUNCTION WRAPPER
# ============================================================

# The Stanford library supplies main()/qMain().
# The student's Core.cpp main() becomes studentMain().

target_compile_definitions(ToneMatrix PRIVATE
    main=qMain
    qMain=studentMain
)

# ============================================================
# 10. WEBASSEMBLY RESOURCE FILES
# ============================================================

if(EMSCRIPTEN)

    # Make res/keyboard.txt available to the browser's
    # virtual file system at /res/keyboard.txt.

    target_link_options(ToneMatrix PRIVATE
        "--preload-file"
        "${TONE_MATRIX_DIR}/res@/res"
    )

endif()

# ============================================================
# 11. APPLICATION OUTPUT
# ============================================================

set_target_properties(ToneMatrix PROPERTIES
    OUTPUT_NAME "ToneMatrix"
)


# ============================================================
# 12. C++ EXCEPTION HANDLING FOR WEBASSEMBLY
# ============================================================

if(EMSCRIPTEN)

    # Stanford's EXPECT_ERROR tests rely on C++ exceptions.
    # Compile both targets with exception support enabled.

    target_compile_options(CS106Support PRIVATE
        -fexceptions
    )

    target_compile_options(ToneMatrix PRIVATE
        -fexceptions
    )

    # Enable exception catching in the final WebAssembly link.

    target_link_options(ToneMatrix PRIVATE
        -fexceptions
    )

endif()

message(STATUS "Tone Matrix source: ${TONE_MATRIX_DIR}")
message(STATUS "Stanford CS106 source: ${CS106_DIR}")
message(STATUS "WebAssembly mode: ${EMSCRIPTEN}")
