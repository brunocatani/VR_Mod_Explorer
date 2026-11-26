cmake_minimum_required(VERSION 4.2)
project(VR_Mod_Explorer VERSION 0.1.0 LANGUAGES CXX)

set(COMMON_LIB_F4VR_PATH "" CACHE PATH "CommonLibF4VR source checkout")
if(NOT EXISTS "${COMMON_LIB_F4VR_PATH}/CommonLibF4/include/F4SE/F4SE.h")
  message(FATAL_ERROR "Set COMMON_LIB_F4VR_PATH to the local CommonLibF4VR checkout")
endif()
set(ENABLE_FALLOUT_F4 OFF CACHE BOOL "" FORCE)
set(ENABLE_FALLOUT_NG OFF CACHE BOOL "" FORCE)
set(ENABLE_FALLOUT_VR ON CACHE BOOL "" FORCE)
set(F4SE_SUPPORT_XBYAK OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory("${COMMON_LIB_F4VR_PATH}/CommonLibF4" CommonLibF4 EXCLUDE_FROM_ALL)
set_property(TARGET CommonLibF4 PROPERTY INTERPROCEDURAL_OPTIMIZATION OFF)
target_compile_options(CommonLibF4 PRIVATE /wd4715)
find_package(spdlog CONFIG REQUIRED)

# RPS UI Framework publishes its API from its own include/ directory, and its theme and preview
# helpers from support/.
set(RPSUI_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../RPS_UI_Framework/include" CACHE PATH "RPS UI Framework public include directory")
get_filename_component(RPSUI_SUPPORT_DIR "${RPSUI_INCLUDE_DIR}/../support" ABSOLUTE)
if(NOT EXISTS "${RPSUI_INCLUDE_DIR}/RPS_UI_Framework/Framework.h")
  message(FATAL_ERROR "RPS UI Framework headers not found in '${RPSUI_INCLUDE_DIR}'; set RPSUI_INCLUDE_DIR.")
endif()

# RPS UI owns the panels' ImGui contexts and renders them. This copy of Dear ImGui only issues
# calls into them, so it is built with RPS UI's shared configuration and without a renderer.
set(IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../devtools/imgui" CACHE PATH "Dear ImGui source checkout")
if(NOT EXISTS "${IMGUI_DIR}/imgui.cpp")
  message(FATAL_ERROR "Dear ImGui not found in '${IMGUI_DIR}'; set IMGUI_DIR.")
endif()
add_library(explorer_imgui STATIC "${IMGUI_DIR}/imgui.cpp" "${IMGUI_DIR}/imgui_draw.cpp"
  "${IMGUI_DIR}/imgui_tables.cpp" "${IMGUI_DIR}/imgui_widgets.cpp")
target_include_directories(explorer_imgui PUBLIC "${IMGUI_DIR}" "${RPSUI_INCLUDE_DIR}" "${RPSUI_SUPPORT_DIR}")
target_compile_features(explorer_imgui PUBLIC cxx_std_23)
target_compile_definitions(explorer_imgui PUBLIC WIN32_LEAN_AND_MEAN NOMINMAX IMGUI_USER_CONFIG="RPS_UI_Framework/ImGuiBuild.h")

# The panel and the item browser, for the game and for the desktop preview, which has no game.
set(EXPLORER_SOURCES
  src/game/SpawnBrowser.cpp
  src/panel/ExplorerPanel.cpp
  src/panel/OnScreenKeyboard.cpp
  src/panel/Style.cpp)

configure_file(cmake/version.rc.in version.rc @ONLY)
add_library(VR_Mod_Explorer SHARED ${EXPLORER_SOURCES}
  src/Host.cpp src/ModsConfig.cpp src/Plugin.cpp src/panel/Panels.cpp "${CMAKE_CURRENT_BINARY_DIR}/version.rc")
target_compile_features(VR_Mod_Explorer PRIVATE cxx_std_23)
target_compile_definitions(VR_Mod_Explorer PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX NOMMNOSOUND UNICODE _UNICODE)
target_compile_options(VR_Mod_Explorer PRIVATE /W4 /wd4715 /utf-8 /Zi /permissive- /external:anglebrackets /external:W0)
target_link_options(VR_Mod_Explorer PRIVATE /DEBUG:FULL)
# Mods Config FO4 VR's client header, copied as is.
target_include_directories(VR_Mod_Explorer PRIVATE src SYSTEM external/ModsConfigFO4)
target_link_libraries(VR_Mod_Explorer PRIVATE CommonLibF4::CommonLibF4 explorer_imgui shell32.lib ole32.lib)
target_precompile_headers(VR_Mod_Explorer PRIVATE src/PCH.h)

# ModExplorerPreview: the panel on the desktop with sample items, without the game (preview/).
add_executable(ModExplorerPreview WIN32 preview/Preview.cpp ${EXPLORER_SOURCES} "${IMGUI_DIR}/backends/imgui_impl_dx11.cpp")
target_include_directories(ModExplorerPreview PRIVATE src "${IMGUI_DIR}/backends")
target_compile_definitions(ModExplorerPreview PRIVATE MOD_EXPLORER_PREVIEW UNICODE _UNICODE)
target_compile_options(ModExplorerPreview PRIVATE /W4 /utf-8 /permissive- /external:anglebrackets /external:W0)
target_link_libraries(ModExplorerPreview PRIVATE explorer_imgui spdlog::spdlog d3d11.lib dxgi.lib d3dcompiler.lib shell32.lib ole32.lib windowscodecs.lib)

# Tests: add executables whose target names contain "Tests" and register them with add_test.
# Keep a test only when it guards a real contract (see the master instructions).
enable_testing()
add_executable(SpawnPluginIdentityTests tests/SpawnPluginIdentityTests.cpp)
target_include_directories(SpawnPluginIdentityTests PRIVATE src)
target_compile_features(SpawnPluginIdentityTests PRIVATE cxx_std_23)
add_test(NAME ModExplorer.SpawnPluginIdentity COMMAND SpawnPluginIdentityTests)

option(POST_BUILD_COPY_PLUGIN "Deploy this DLL, its PDB and data/mod" OFF)
set(COPY_PLUGIN_BASE_PATH "" CACHE PATH "MO2 mod root for this plugin")
if(POST_BUILD_COPY_PLUGIN)
  if(COPY_PLUGIN_BASE_PATH STREQUAL "")
    message(FATAL_ERROR "COPY_PLUGIN_BASE_PATH is required for deployment")
  endif()
  add_custom_command(TARGET VR_Mod_Explorer POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${COPY_PLUGIN_BASE_PATH}/F4SE/Plugins"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:VR_Mod_Explorer>" "${COPY_PLUGIN_BASE_PATH}/F4SE/Plugins/"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_PDB_FILE:VR_Mod_Explorer>" "${COPY_PLUGIN_BASE_PATH}/F4SE/Plugins/"
    # data/mod: the mod's page in Mods Config FO4 VR.
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${PROJECT_SOURCE_DIR}/data/mod" "${COPY_PLUGIN_BASE_PATH}"
    COMMENT "Deploying VR_Mod_Explorer DLL and PDB")
endif()

# Tests share build-fast but stay out of the default build, so building and deploying the
# plugin never compiles them. Build them with `--target build_tests`, then run ctest.
function(fo4dev_collect_targets directory result)
  get_property(targets DIRECTORY "${directory}" PROPERTY BUILDSYSTEM_TARGETS)
  get_property(children DIRECTORY "${directory}" PROPERTY SUBDIRECTORIES)
  foreach(child IN LISTS children)
    cmake_path(IS_PREFIX CMAKE_SOURCE_DIR "${child}" NORMALIZE child_is_ours)
    if(child_is_ours)
      fo4dev_collect_targets("${child}" child_targets)
      list(APPEND targets ${child_targets})
    endif()
  endforeach()
  set(${result} ${targets} PARENT_SCOPE)
endfunction()
fo4dev_collect_targets("${CMAKE_SOURCE_DIR}" fo4dev_targets)
add_custom_target(build_tests)
foreach(fo4dev_target IN LISTS fo4dev_targets)
  get_target_property(fo4dev_target_type ${fo4dev_target} TYPE)
  string(TOLOWER "${fo4dev_target}" fo4dev_target_name)
  if(fo4dev_target_name MATCHES "test" AND fo4dev_target_type MATCHES "^(EXECUTABLE|STATIC_LIBRARY|OBJECT_LIBRARY)$")
    set_target_properties(${fo4dev_target} PROPERTIES EXCLUDE_FROM_ALL TRUE)
    if(fo4dev_target_type STREQUAL "EXECUTABLE")
      add_dependencies(build_tests ${fo4dev_target})
    endif()
  endif()
endforeach()
