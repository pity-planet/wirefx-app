# .wirefx
#
#   rig_dsp       static library: every .cpp under Source/dsp and Source/engine
#   <test name>   one program per Tests/*.cpp, linked with rig_dsp; shared parts of
#                 tests go into headers or a subfolder, which are not programs
#   Bench         Tests/Bench.cpp, measures every registered effect
#   ModularRig    the plug-in and the standalone app, once Source/plugin exists
#
# Sources are found by globbing, so adding a file needs no change here. While some
# families do not compile yet, -DMR_FAMILIES="drive;delay" builds the others.
# Keep the build folder outside the source tree and its path short: Windows
# limits a path to 260 characters. The presets and scripts/ take care of that.

cmake_minimum_required (VERSION 3.25)

option (MR_UNIVERSAL "macOS: build for Apple silicon and Intel in one file" OFF)
if (CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
    # Both have to be known before project() looks for a compiler.
    set (CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Oldest macOS the result runs on")
    if (MR_UNIVERSAL)
        set (CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Architectures to build" FORCE)
    endif()
endif()

project (ModularRig VERSION 0.1.0 LANGUAGES C CXX)

get_property (multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if (NOT multi_config AND NOT CMAKE_BUILD_TYPE)
    set (CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# --- options ------------------------------------------------------------------
if (DEFINED ENV{MR_DEPS_DIR})
    set (deps_default "$ENV{MR_DEPS_DIR}")
elseif (WIN32)
    set (deps_default "$ENV{LOCALAPPDATA}/ModularRig/deps")
elseif (APPLE)
    set (deps_default "$ENV{HOME}/Library/Caches/ModularRig/deps")
else()
    set (deps_default "$ENV{HOME}/.cache/ModularRig/deps")
endif()
file (TO_CMAKE_PATH "${deps_default}" deps_default)
set (MR_DEPS_DIR "${deps_default}" CACHE PATH "Folder holding JUCE, nam, eigen and json (see scripts/fetch-deps)")

option (MR_AVX2 "Use AVX2 and FMA on x86-64; needs a processor from 2013 or later" ON)
option (MR_BUILD_TESTS "Build the programs in Tests" ON)
option (MR_BUILD_PLUGIN "Build the plug-in and the app when Source/plugin exists" ON)
set (MR_FAMILIES "" CACHE STRING "Effect families to compile, for example drive;delay. Empty: all of them")

# --- libraries ----------------------------------------------------------------
foreach (needed nam/NAM/get_dsp.h eigen/Eigen/Dense json/single_include/nlohmann/json.hpp)
    if (NOT EXISTS "${MR_DEPS_DIR}/${needed}")
        message (FATAL_ERROR "${MR_DEPS_DIR}/${needed} is missing. "
            "Run scripts/fetch-deps, or point MR_DEPS_DIR at the folder with the libraries.")
    endif()
endforeach()

# Warns when a library is not at the commit it was tested with.
set_property (DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/scripts/deps.txt")
file (STRINGS "${CMAKE_SOURCE_DIR}/scripts/deps.txt" pins REGEX "^[A-Za-z]")
foreach (pin IN LISTS pins)
    string (REGEX REPLACE "[ \t\r]+" ";" pin "${pin}")
    list (GET pin 0 folder)
    list (GET pin 3 commit)
    if (EXISTS "${MR_DEPS_DIR}/${folder}/.git/HEAD")
        file (READ "${MR_DEPS_DIR}/${folder}/.git/HEAD" head)
        string (STRIP "${head}" head)
        if (NOT head STREQUAL commit)
            message (WARNING "${folder} is at '${head}', but this project was tested with ${commit}. Run scripts/fetch-deps.")
        endif()
    endif()
endforeach()

# --- compiler settings shared by everything -------------------------------------
set (CMAKE_CXX_STANDARD 20)
set (CMAKE_CXX_STANDARD_REQUIRED ON)
set (CMAKE_CXX_EXTENSIONS OFF)
set (CMAKE_POSITION_INDEPENDENT_CODE ON)
# Two plug-ins in one host may both contain NAM. With visible symbols macOS would
# merge their registries of model types, and the second plug-in would not load.
set (CMAKE_CXX_VISIBILITY_PRESET hidden)
set (CMAKE_VISIBILITY_INLINES_HIDDEN ON)
# The result runs without the Visual C++ redistributable.
set (CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set_property (GLOBAL PROPERTY USE_FOLDERS ON)

string (TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" processor)
# Strict arithmetic, also without fused multiply-adds: NaN checks work, and the same
# code gives the same bits whatever the block size, which tests rely on. Fusing would
# save a circuit block 2 % of its time. Only NAM is compiled with fast arithmetic.
add_library (rig_options INTERFACE)
target_compile_features (rig_options INTERFACE cxx_std_20)
if (MSVC)
    target_compile_options (rig_options INTERFACE /utf-8 /bigobj /permissive- /Zc:__cplusplus /EHsc)
    target_compile_definitions (rig_options INTERFACE NOMINMAX _CRT_SECURE_NO_WARNINGS)
    if (MR_AVX2 AND processor MATCHES "amd64|x86_64|x64")
        target_compile_options (rig_options INTERFACE /arch:AVX2)
    endif()
else()
    target_compile_options (rig_options INTERFACE -ffp-contract=off -fno-math-errno)
    if (MR_AVX2)
        if (APPLE)
            # Only the Intel half of a universal file understands these.
            target_compile_options (rig_options INTERFACE "SHELL:-Xarch_x86_64 -mavx2" "SHELL:-Xarch_x86_64 -mfma")
        elseif (processor MATCHES "amd64|x86_64|x64")
            target_compile_options (rig_options INTERFACE -mavx2 -mfma)
        endif()
    endif()
endif()

add_library (rig_warnings INTERFACE)
if (MSVC)
    # 4324: "structure was padded due to alignment specifier", which is the point of one.
    target_compile_options (rig_warnings INTERFACE /W4 /wd4324)
else()
    # Lists of parameters leave out the last fields of ParamSpec, which have defaults.
    target_compile_options (rig_warnings INTERFACE -Wall -Wextra -Wno-missing-field-initializers)
endif()

find_package (Threads REQUIRED)

# --- Neural Amp Modeler ---------------------------------------------------------
# NAM's model types register themselves from static objects that nothing refers
# to. Inside a static library the linker would drop them, and every model would
# fail with "No config parser registered". rig_dsp therefore passes the object
# files on to whatever program or plug-in links it.
#
# deps/nam/NAM is left off the include path on purpose: its dsp.h and our Dsp.h
# are the same name on Windows and macOS. Write #include <NAM/get_dsp.h>.
file (GLOB nam_sources CONFIGURE_DEPENDS "${MR_DEPS_DIR}/nam/NAM/*.cpp" "${MR_DEPS_DIR}/nam/NAM/wavenet/*.cpp")
add_library (rig_nam OBJECT ${nam_sources})
target_link_libraries (rig_nam PUBLIC rig_options)
target_compile_definitions (rig_nam PUBLIC NAM_ENABLE_A2_FAST)
target_include_directories (rig_nam SYSTEM PUBLIC
    "${MR_DEPS_DIR}/nam"
    "${MR_DEPS_DIR}/eigen"
    "${MR_DEPS_DIR}/json/single_include"
    "${MR_DEPS_DIR}/json/single_include/nlohmann")
if (MSVC)
    target_compile_options (rig_nam PRIVATE /W0)
    set (fast_math /fp:fast)
else()
    target_compile_options (rig_nam PRIVATE -w)
    set (fast_math -ffast-math -fno-finite-math-only -ffp-contract=fast)
endif()
# The arithmetic of the networks may be reordered, which makes a standard capture
# a third faster (4.7 instead of 7.3 % of a core). linear.cpp and wav.cpp are left
# out because they look for NaN and infinity in the files they are given.
set (fast_sources ${nam_sources})
list (FILTER fast_sources EXCLUDE REGEX "/(linear|wav)\\.cpp$")
set_source_files_properties (${fast_sources} PROPERTIES COMPILE_OPTIONS "${fast_math}")
set_target_properties (rig_nam PROPERTIES FOLDER libraries)

# --- list of effect families ----------------------------------------------------
# Every Source/dsp/effects/<family>/register.h declares a function,
#     void register<Family> (Registry&);
# and Catalog.cpp calls all of them through the file written here. A header may
# declare others that this one calls; the one with the folder's name counts.
file (GLOB family_headers CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/Source/dsp/effects/*/register.h")
file (GLOB family_sources CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/Source/dsp/effects/*/*.cpp")
set (family_includes "")
set (family_entries "")
set (family_names "")
foreach (header IN LISTS family_headers)
    cmake_path (GET header PARENT_PATH folder)
    cmake_path (GET folder FILENAME family)
    if (MR_FAMILIES AND NOT family IN_LIST MR_FAMILIES)
        continue()
    endif()
    set_property (DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${header}")
    file (READ "${header}" text)
    string (REGEX REPLACE "//[^\n]*" "" text "${text}")
    string (REGEX MATCHALL "void[ \t\r\n]+register[A-Za-z0-9_]+[ \t]*\\([ \t]*(mr::)?Registry[ \t]*&" found "${text}")
    set (function "")
    foreach (declaration IN LISTS found)
        string (REGEX REPLACE "^void[ \t\r\n]+(register[A-Za-z0-9_]+).*$" "\\1" candidate "${declaration}")
        string (TOLOWER "${candidate}" candidate_name)
        string (REGEX REPLACE "[^a-z0-9]" "" family_name "${family}")
        if (candidate_name STREQUAL "register${family_name}")
            set (function "${candidate}")
        endif()
    endforeach()
    if (NOT function)
        message (FATAL_ERROR "${header} has to declare 'void register<Family> (Registry&);' in namespace mr, with the name of its folder. "
            "Set MR_FAMILIES to build without this family.")
    endif()
    string (APPEND family_includes "#include \"dsp/effects/${family}/register.h\"\n")
    string (APPEND family_entries "    { \"${family}\", &mr::${function} },\n")
    list (APPEND family_names "${family}")
endforeach()

foreach (source IN LISTS family_sources)
    cmake_path (GET source PARENT_PATH folder)
    if (NOT EXISTS "${folder}/register.h")
        list (APPEND unregistered "${folder}")
    endif()
endforeach()
list (REMOVE_DUPLICATES unregistered)
foreach (folder IN LISTS unregistered)
    message (WARNING "${folder} has effects but no register.h, so none of them reaches the catalogue.")
endforeach()

# The players for captures and impulse responses are not models of anything and
# live outside the families. Their ids start with "file.".
if (EXISTS "${CMAKE_SOURCE_DIR}/Source/dsp/blocks/FileBlocks.h" AND (NOT MR_FAMILIES OR "file" IN_LIST MR_FAMILIES))
    string (APPEND family_includes "#include \"dsp/blocks/FileBlocks.h\"\n")
    string (APPEND family_entries "    { \"file\", &mr::registerFileBlocks },\n")
    list (APPEND family_names file)
endif()

file (CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/generated/CatalogFamilies.inc" CONTENT
"// Written by CMake from Source/dsp/effects/*/register.h. Do not edit.
@family_includes@
namespace mr
{
namespace
{
const std::vector<Family> kFamilies {
@family_entries@};
} // namespace
} // namespace mr
" @ONLY)
message (STATUS "Effect families: ${family_names}")

# --- the library ----------------------------------------------------------------
file (GLOB_RECURSE rig_sources CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/Source/dsp/*.cpp"    "${CMAKE_SOURCE_DIR}/Source/dsp/*.h"
    "${CMAKE_SOURCE_DIR}/Source/engine/*.cpp" "${CMAKE_SOURCE_DIR}/Source/engine/*.h")
if (MR_FAMILIES)
    foreach (source IN LISTS rig_sources)
        if (source MATCHES "/Source/dsp/effects/([^/]+)/" AND NOT CMAKE_MATCH_1 IN_LIST MR_FAMILIES)
            list (REMOVE_ITEM rig_sources "${source}")
        endif()
    endforeach()
endif()

add_library (rig_dsp STATIC ${rig_sources})
target_include_directories (rig_dsp PUBLIC "${CMAKE_SOURCE_DIR}/Source" PRIVATE "${CMAKE_BINARY_DIR}/generated")
target_link_libraries (rig_dsp
    PUBLIC rig_options Threads::Threads
    PRIVATE rig_warnings
    INTERFACE "$<TARGET_OBJECTS:rig_nam>")
# Only NAM's headers and macros. Linking the object library itself as well would
# hand its files to the next linker twice.
target_include_directories (rig_dsp SYSTEM PUBLIC "$<TARGET_PROPERTY:rig_nam,INTERFACE_SYSTEM_INCLUDE_DIRECTORIES>")
target_compile_definitions (rig_dsp PUBLIC "$<TARGET_PROPERTY:rig_nam,INTERFACE_COMPILE_DEFINITIONS>")

# --- tests ----------------------------------------------------------------------
#   ctest -LE "bench|open"   checks with a known right answer, minutes. They have to pass.
#   ctest -L open            programs with checks that do not hold today. Tests/open-items.txt says why, one line for
#                            each. A program leaves that list when it passes; nothing else is a reason to add one.
#   ctest -L window          the pages of the window, which is never shown (MR_BUILD_APP_TEST)
#   ctest -L bench           the bench, one run per effect family
set (open_items "")
set (open_list "${CMAKE_SOURCE_DIR}/Tests/open-items.txt")
if (EXISTS "${open_list}")
    set_property (DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${open_list}")
    file (STRINGS "${open_list}" open_lines REGEX "^[A-Za-z]")
    foreach (line IN LISTS open_lines)
        string (REGEX REPLACE "[ \t:].*$" "" name "${line}")
        list (APPEND open_items "${name}")
    endforeach()
endif()
if (MR_BUILD_TESTS)
    enable_testing()
    file (GLOB test_sources CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/Tests/*.cpp")
    # A test called ...<Family>Test... or that includes a family's files needs that family.
    set (left_out "")
    if (MR_FAMILIES)
        file (GLOB family_folders CONFIGURE_DEPENDS LIST_DIRECTORIES true "${CMAKE_SOURCE_DIR}/Source/dsp/effects/*")
        foreach (folder IN LISTS family_folders)
            cmake_path (GET folder FILENAME family)
            if (NOT family IN_LIST MR_FAMILIES)
                list (APPEND left_out "${family}")
            endif()
        endforeach()
        if (NOT "file" IN_LIST MR_FAMILIES)
            list (APPEND left_out fileblocks)       # Source/dsp/blocks
        endif()
    endif()
    foreach (source IN LISTS test_sources)
        cmake_path (GET source STEM name)
        string (TOLOWER "${name}" lower_name)
        file (STRINGS "${source}" family_includes_of_test REGEX "^#include +\"[^\"]*dsp/(effects|blocks)/")
        set (needs "")
        foreach (family IN LISTS left_out)
            if (lower_name MATCHES "${family}test" OR family_includes_of_test MATCHES "dsp/effects/${family}/"
                OR (family STREQUAL "fileblocks" AND family_includes_of_test MATCHES "dsp/blocks/"))
                set (needs "${family}")
            endif()
        endforeach()
        if (needs)
            message (STATUS "Without ${needs}: ${name} is left out")
            continue()
        endif()
        add_executable (${name} "${source}")
        target_link_libraries (${name} PRIVATE rig_dsp rig_warnings)
        set_target_properties (${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin" FOLDER tests)
        # Bench and ReferenceRender are tools: they want to be told what to do.
        if (NOT name STREQUAL "Bench" AND NOT name STREQUAL "ReferenceRender")
            add_test (NAME ${name} COMMAND ${name})
            set_tests_properties (${name} PROPERTIES TIMEOUT 600)
            # Plays several hundred presets, each in three scenes.
            if (name STREQUAL "StarterRigsTest")
                set_tests_properties (${name} PROPERTIES TIMEOUT 1200)
            endif()
            if (name IN_LIST open_items)
                set_tests_properties (${name} PROPERTIES LABELS open)
            endif()
        endif()
        if (name STREQUAL "StartsTest" OR name STREQUAL "ClickTest")
            set_tests_properties (${name} PROPERTIES TIMEOUT 1200)       # plays every start through the engine a dozen times
        endif()
    endforeach()
    if (TARGET Bench)
        foreach (family IN LISTS family_names)
            add_test (NAME Bench.${family} COMMAND Bench --family ${family} --out "${CMAKE_BINARY_DIR}/bench/${family}.json")
            # The bench measures CPU time and uses every core itself.
            set_tests_properties (Bench.${family} PROPERTIES LABELS bench RUN_SERIAL ON TIMEOUT 600)
        endforeach()
    endif()
endif()

# --- plug-in and app --------------------------------------------------------------
if (MR_BUILD_PLUGIN AND IS_DIRECTORY "${CMAKE_SOURCE_DIR}/Source/plugin")
    if (NOT EXISTS "${MR_DEPS_DIR}/JUCE/CMakeLists.txt")
        message (FATAL_ERROR "${MR_DEPS_DIR}/JUCE is missing. Run scripts/fetch-deps, or set MR_BUILD_PLUGIN to OFF.")
    endif()
    add_subdirectory ("${MR_DEPS_DIR}/JUCE" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)

    set (formats VST3 Standalone)
    if (APPLE)
        list (APPEND formats AU)
    endif()

    # JUCE makes the icon of the Mac app from one picture. Windows gets a file with a drawing for each small size.
    set (icon "")
    if (NOT WIN32)
        set (icon ICON_BIG "${CMAKE_SOURCE_DIR}/Source/plugin/brand/icon-1024.png")
    endif()
    juce_add_plugin (ModularRig
        # Files are called wirefx, everything the player reads says .wirefx: see Source/plugin/Brand.h.
        PRODUCT_NAME "wirefx"
        PLUGIN_NAME ".wirefx"
        DESCRIPTION "Effects, amps and instruments for guitar, bass and voice"
        COMPANY_NAME "wirefx"
        ${icon}
        PLIST_TO_MERGE "<plist version=\"1.0\"><dict><key>CFBundleDisplayName</key><string>.wirefx</string></dict></plist>"
        COMPANY_COPYRIGHT "Copyright 2026 yhk."
        COMPANY_WEBSITE ""
        COMPANY_EMAIL ""
        BUNDLE_ID "com.wirefx.wirefx"
        PLUGIN_MANUFACTURER_CODE Mrig
        PLUGIN_CODE Mdrg
        FORMATS ${formats}
        VST3_CATEGORIES Fx
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT TRUE
        # With MIDI input JUCE would pick the "music effect" type, which Logic does
        # not offer on audio tracks. A guitar plug-in has to load there.
        AU_MAIN_TYPE kAudioUnitType_Effect
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        # Without this macOS gives the app silence instead of the guitar.
        MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT ".wirefx needs the audio input to hear your guitar."
        NEEDS_CURL FALSE
        NEEDS_WEB_BROWSER FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE)

    # Whatever lies outside dsp and engine may use JUCE and belongs to the plug-in.
    file (GLOB_RECURSE plugin_sources CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/Source/*.cpp" "${CMAKE_SOURCE_DIR}/Source/*.h")
    list (FILTER plugin_sources EXCLUDE REGEX "/Source/(dsp|engine)/")
    target_sources (ModularRig PRIVATE ${plugin_sources})
    if (APPLE)
        target_sources (ModularRig PRIVATE "${CMAKE_SOURCE_DIR}/Source/plugin/Mac.mm")
        target_link_libraries (ModularRig PRIVATE "-framework AppKit" "-framework Carbon")
    endif()
    # The marks of the house and the posters, inside the program.
    file (GLOB brand_files CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/Source/plugin/brand/posters/*.jpg" "${CMAKE_SOURCE_DIR}/Source/plugin/brand/yhk/*.svg")
    juce_add_binary_data (BrandFiles HEADER_NAME BrandFiles.h NAMESPACE brandfiles SOURCES ${brand_files})
    set_target_properties (BrandFiles PROPERTIES POSITION_INDEPENDENT_CODE ON FOLDER plugin)
    target_link_libraries (ModularRig PRIVATE BrandFiles)
    if (WIN32)
        target_sources (ModularRig_Standalone PRIVATE "${CMAKE_SOURCE_DIR}/Source/plugin/brand/wirefx.rc")
        set_source_files_properties ("${CMAKE_SOURCE_DIR}/Source/plugin/brand/wirefx.rc" TARGET_DIRECTORY ModularRig_Standalone PROPERTIES OBJECT_DEPENDS "${CMAKE_SOURCE_DIR}/Source/plugin/brand/wirefx.ico")
    endif()

    target_compile_definitions (ModularRig PUBLIC
        JUCE_ASIO=$<BOOL:${WIN32}>
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1
        JUCE_STRICT_REFCOUNTEDPOINTER=1)
    target_link_libraries (ModularRig
        PRIVATE rig_dsp juce::juce_audio_utils
        PUBLIC rig_options)

    # Runs the processor with every starter rig, and the pages of the window: Tests/app.
    option (MR_BUILD_APP_TEST "Build the tests of the plug-in and its window" OFF)
    if (MR_BUILD_APP_TEST)
        set (app_tests ProcessorTest)
        # These click and type in a window that is never shown. JUCE can deliver the messages
        # one by one, as they need it, on Windows and Linux only.
        if (NOT APPLE)
            list (APPEND app_tests GridTest LooperPanelTest ReversePanelTest DrumPanelTest StagePanelTest RecorderPanelTest RigBrowserTest SetupPanelTest SearchTest TracksTest NoteTracksTest StudioTest SetListTest FlashTest MyStartsTest PicturesTest MasterPanelTest KeysPanelTest NoticesTest EditorTest EditorCost CompareTest NoSoundTest StageLockTest BandStripTest)
        endif()
        list (APPEND app_tests PlacesTest)
        if (NOT APPLE)
            list (APPEND app_tests LevelTest)
        endif()
        enable_testing()
        # The plug-in's library holds JUCE already, compiled with the settings the pages expect. Linking the module itself
        # would compile all of it once more for every program: forty files each.
        add_library (window_tests INTERFACE)
        target_include_directories (window_tests INTERFACE "$<TARGET_PROPERTY:ModularRig,INCLUDE_DIRECTORIES>")
        target_compile_definitions (window_tests INTERFACE "$<TARGET_PROPERTY:ModularRig,COMPILE_DEFINITIONS>")
        target_link_libraries (window_tests INTERFACE ModularRig rig_dsp)
        foreach (test IN LISTS app_tests)
            add_executable (${test} Tests/app/${test}.cpp)
            set_target_properties (${test} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin" FOLDER tests)
            target_link_libraries (${test} PRIVATE window_tests)
            # They work with the timers of the window, in real time, and write beside themselves: one at a time, in a folder of their own.
            set (place "${CMAKE_BINARY_DIR}/window/${test}")
            file (MAKE_DIRECTORY "${place}")
            add_test (NAME ${test} COMMAND ${test} WORKING_DIRECTORY "${place}")
            set_tests_properties (${test} PROPERTIES LABELS window RUN_SERIAL ON TIMEOUT 900)
        endforeach()
        # Loads the VST3 as a DAW does. It needs the finished plug-in, so it is not among the others.
        option (MR_BUILD_HOST_TEST "Build the program that loads the finished VST3 as a DAW does" OFF)
        if (MR_BUILD_HOST_TEST AND TARGET ModularRig_VST3)
            juce_add_console_app (HostTest PRODUCT_NAME HostTest VERSION 0.1.0)
            target_sources (HostTest PRIVATE Tests/host/HostTest.cpp)
            target_compile_definitions (HostTest PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
            target_link_libraries (HostTest PRIVATE rig_options juce::juce_audio_processors)
            add_dependencies (HostTest ModularRig_VST3)
            get_target_property (vst3 ModularRig_VST3 JUCE_PLUGIN_ARTEFACT_FILE)
            add_test (NAME HostTest COMMAND HostTest "${vst3}")
            set_tests_properties (HostTest PROPERTIES LABELS "window;host" RUN_SERIAL ON TIMEOUT 300)
        endif()
        # StudioLoad run|memory: what the studio costs in time and memory.
        foreach (tool DeviceSheet StudioLoad ManualData)
            add_executable (${tool} tools/${tool}.cpp)
            target_link_libraries (${tool} PRIVATE window_tests)
        endforeach()
    endif()

    # The plug-in's own additions: icon, embedded files, more JUCE modules.
    include ("${CMAKE_SOURCE_DIR}/Source/plugin/plugin.cmake" OPTIONAL)
endif()

# Lists every block with its parameters as JSON: cmake --build . --target CatalogDump
add_executable (CatalogDump EXCLUDE_FROM_ALL tools/CatalogDump.cpp)
target_link_libraries (CatalogDump PRIVATE rig_dsp)

# Which dials do nothing while a switch stands where it stands: Relevance > Source/plugin/RelevanceTable.inc
add_executable (Relevance EXCLUDE_FROM_ALL tools/Relevance.cpp)
target_link_libraries (Relevance PRIVATE rig_dsp)

# How far the gains of the presets go down so that they answer the hand: PresetTouch tools/dev/preset-touch.txt > Source/plugin/Touch.inc
add_executable (PresetTouch EXCLUDE_FROM_ALL tools/PresetTouch.cpp)
target_link_libraries (PresetTouch PRIVATE rig_dsp)
