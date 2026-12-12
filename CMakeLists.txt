cmake_minimum_required(VERSION 3.20)
project(KenshiSquadManager LANGUAGES CXX)

if (NOT WIN32)
    message(FATAL_ERROR "Kenshi-Squad-Manager is a 64-bit Windows plugin.")
endif()
if (NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Build with the x64 generator (-A x64).")
endif()

set(KENSHILIB_ROOT "" CACHE PATH "Directory that contains Include/ and KenshiLib.lib")
set(KENSHILIB_INCLUDE "" CACHE PATH "KenshiLib Include directory (v0.5.0 headers)")
set(KENSHILIB_LIBRARY "" CACHE PATH "KenshiLib.lib import library from the v0.5.0 release")
set(BOOST_INCLUDE "" CACHE PATH "Boost 1.60.0 root (the directory that contains boost/)")

if (KENSHILIB_INCLUDE STREQUAL "" AND NOT KENSHILIB_ROOT STREQUAL "")
    set(KENSHILIB_INCLUDE "${KENSHILIB_ROOT}/Include")
endif()
if (KENSHILIB_LIBRARY STREQUAL "" AND NOT KENSHILIB_ROOT STREQUAL "")
    set(KENSHILIB_LIBRARY "${KENSHILIB_ROOT}/KenshiLib.lib")
endif()

if (NOT EXISTS "${KENSHILIB_INCLUDE}/kenshi/Character.h")
    message(FATAL_ERROR "KENSHILIB_INCLUDE must point at KenshiLib v0.5.0 Include/ (missing kenshi/Character.h).")
endif()
if (NOT EXISTS "${KENSHILIB_LIBRARY}")
    message(FATAL_ERROR "KENSHILIB_LIBRARY must be the KenshiLib.lib shipped with KenshiLib v0.5.0.")
endif()
if (NOT EXISTS "${BOOST_INCLUDE}/boost/unordered_map.hpp")
    message(FATAL_ERROR "BOOST_INCLUDE must be Boost 1.60.0 (missing boost/unordered_map.hpp).")
endif()

get_filename_component(KENSHILIB_REPO "${KENSHILIB_INCLUDE}" DIRECTORY)

# KenshiLib's git checkout keeps these under Libraries/ogre and Libraries/mygui.
# KenshiLib_Examples_deps keeps the same files directly in Libraries/.
set(OGRE_LIBRARY "" CACHE FILEPATH "OgreMain_x64.lib from the KenshiLib checkout or KenshiLib_Examples_deps")
set(MYGUI_LIBRARY "" CACHE FILEPATH "MyGUIEngine_x64.lib from the KenshiLib checkout or KenshiLib_Examples_deps")
if (NOT EXISTS "${OGRE_LIBRARY}")
    foreach(candidate
        "${KENSHILIB_REPO}/Libraries/ogre/OgreMain_x64.lib"
        "${KENSHILIB_REPO}/Libraries/OgreMain_x64.lib")
        if (EXISTS "${candidate}")
            set(OGRE_LIBRARY "${candidate}" CACHE FILEPATH "OgreMain_x64.lib from the KenshiLib checkout or KenshiLib_Examples_deps" FORCE)
            break()
        endif()
    endforeach()
endif()
if (NOT EXISTS "${MYGUI_LIBRARY}")
    foreach(candidate
        "${KENSHILIB_REPO}/Libraries/mygui/MyGUIEngine_x64.lib"
        "${KENSHILIB_REPO}/Libraries/MyGUIEngine_x64.lib")
        if (EXISTS "${candidate}")
            set(MYGUI_LIBRARY "${candidate}" CACHE FILEPATH "MyGUIEngine_x64.lib from the KenshiLib checkout or KenshiLib_Examples_deps" FORCE)
            break()
        endif()
    endforeach()
endif()
if (NOT EXISTS "${OGRE_LIBRARY}" OR NOT EXISTS "${MYGUI_LIBRARY}")
    message(FATAL_ERROR "OgreMain_x64.lib and MyGUIEngine_x64.lib were not found under ${KENSHILIB_REPO}/Libraries (ogre/ and mygui/, or directly in Libraries/).")
endif()

# CMake's newer MSVC rules pass /MANIFEST:EMBED. The VS 2010 linker rejects that option.
if (MSVC AND MSVC_VERSION LESS 1700)
    foreach(flag_var
        CMAKE_EXE_LINKER_FLAGS
        CMAKE_SHARED_LINKER_FLAGS
        CMAKE_MODULE_LINKER_FLAGS
        CMAKE_EXE_LINKER_FLAGS_DEBUG
        CMAKE_EXE_LINKER_FLAGS_RELEASE
        CMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO
        CMAKE_EXE_LINKER_FLAGS_MINSIZEREL
        CMAKE_SHARED_LINKER_FLAGS_DEBUG
        CMAKE_SHARED_LINKER_FLAGS_RELEASE
        CMAKE_SHARED_LINKER_FLAGS_RELWITHDEBINFO
        CMAKE_SHARED_LINKER_FLAGS_MINSIZEREL)
        if (DEFINED ${flag_var})
            string(REPLACE "/MANIFEST:EMBED" "" ${flag_var} "${${flag_var}}")
        endif()
    endforeach()
endif()

add_library(KenshiSquadManager SHARED
    src/json_mini.cpp
    src/grade.cpp
    src/log.cpp
    src/config.cpp
    src/squad.cpp
    src/kits.cpp
    src/items.cpp
    src/jobs.cpp
    src/catalog.cpp
    src/modules/combat.cpp
    src/modules/healing.cpp
    src/modules/feeding.cpp
    src/modules/looting.cpp
    src/modules/unload.cpp
    src/modules/cooking.cpp
    src/mcm.cpp
    src/mcm_loot.cpp
    src/plugin.cpp
)

set_target_properties(KenshiSquadManager PROPERTIES
    OUTPUT_NAME "Kenshi-Squad-Manager"
    PREFIX ""
)

target_include_directories(KenshiSquadManager PRIVATE
    "${CMAKE_SOURCE_DIR}/src"
    "${CMAKE_SOURCE_DIR}/shared"
    "${KENSHILIB_INCLUDE}"
    "${KENSHILIB_INCLUDE}/kenshi"
    "${KENSHILIB_INCLUDE}/ogre"
    "${BOOST_INCLUDE}"
)

# KenshiLib headers (PerfTimer.h) call CreateMutex with a wide string, which
# requires the Unicode Windows API. Kenshi's own projects use CharacterSet Unicode.
target_compile_definitions(KenshiSquadManager PRIVATE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    UNICODE
    _UNICODE
    _CRT_SECURE_NO_WARNINGS
    _HAS_AUTO_PTR_ETC=1
)

if (MSVC)
    target_compile_options(KenshiSquadManager PRIVATE /W3 /EHsc)
    # /permissive arrived with VS 2017. VS 2010 warns D9002 and ignores it.
    if (MSVC_VERSION GREATER_EQUAL 1910)
        target_compile_options(KenshiSquadManager PRIVATE /permissive)
    endif()
    # VS2010 (v100) has no /std: flag. Newer hosts need C++14 so Boost 1.60
    # and the Ogre headers still accept throw() and the register keyword.
    if (MSVC_VERSION GREATER_EQUAL 1900)
        target_compile_options(KenshiSquadManager PRIVATE /std:c++14)
    endif()
    if (MSVC_VERSION LESS 1700)
        target_compile_options(KenshiSquadManager PRIVATE "/FI${CMAKE_SOURCE_DIR}/src/msvc_compat.h")
        target_link_options(KenshiSquadManager PRIVATE "/MANIFEST:NO")
    endif()
    # Without /GL and /LTCG, &PlayerInterface::updateUT points at a jump thunk
    # inside this DLL. KenshiLib::GetRealAddress then asserts at startup.
    target_compile_options(KenshiSquadManager PRIVATE $<$<CONFIG:Release>:/GL>)
    target_link_options(KenshiSquadManager PRIVATE $<$<CONFIG:Release>:/LTCG>)
endif()

target_link_libraries(KenshiSquadManager PRIVATE
    "${KENSHILIB_LIBRARY}"
    "${OGRE_LIBRARY}"
    "${MYGUI_LIBRARY}"
)

add_custom_command(TARGET KenshiSquadManager POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:KenshiSquadManager>/Kenshi-Squad-Manager"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:KenshiSquadManager>" "$<TARGET_FILE_DIR:KenshiSquadManager>/Kenshi-Squad-Manager/"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/Kenshi-Squad-Manager/mod-config.json" "$<TARGET_FILE_DIR:KenshiSquadManager>/Kenshi-Squad-Manager/"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/Kenshi-Squad-Manager/RE_Kenshi.json" "$<TARGET_FILE_DIR:KenshiSquadManager>/Kenshi-Squad-Manager/"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/Kenshi-Squad-Manager/Kenshi-Squad-Manager.mod" "$<TARGET_FILE_DIR:KenshiSquadManager>/Kenshi-Squad-Manager/"
    VERBATIM
)

add_executable(json_mini_test
    tests/json_mini_test.cpp
    src/json_mini.cpp
    src/grade.cpp
    src/config.cpp
)
target_include_directories(json_mini_test PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_compile_definitions(json_mini_test PRIVATE _CRT_SECURE_NO_WARNINGS)
file(TO_CMAKE_PATH "${CMAKE_SOURCE_DIR}/Kenshi-Squad-Manager/mod-config.json" KSM_TEST_CONFIG_PATH)
target_compile_definitions(json_mini_test PRIVATE "KSM_TEST_CONFIG_PATH=\"${KSM_TEST_CONFIG_PATH}\"")
if (MSVC AND MSVC_VERSION GREATER_EQUAL 1900)
    target_compile_options(json_mini_test PRIVATE /std:c++14 /W3)
endif()
if (MSVC AND MSVC_VERSION LESS 1700)
    target_link_options(json_mini_test PRIVATE "/MANIFEST:NO")
endif()

enable_testing()
add_test(NAME json_mini_test COMMAND json_mini_test)
