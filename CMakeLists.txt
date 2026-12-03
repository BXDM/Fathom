cmake_minimum_required(VERSION 3.20)
project(Fathom VERSION 0.2.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# 前端产物（web/scripts/embed.mjs 生成）：assets.rc + assets_index.inc + *.gz
set(DS_GEN ${CMAKE_SOURCE_DIR}/build/generated)
if(NOT EXISTS ${DS_GEN}/assets_index.inc)
  file(MAKE_DIRECTORY ${DS_GEN})
  file(WRITE ${DS_GEN}/assets_index.inc "// 尚未构建前端：先运行 ./build.sh web\n")
  file(WRITE ${DS_GEN}/assets.rc "/* empty */\n")
endif()

set(DS_CORE src/core/tree.cpp src/core/query.cpp src/core/classify.cpp src/core/analysis.cpp src/scan/ntfs_parse.cpp)

add_executable(Fathom WIN32
  src/main.cpp
  ${DS_CORE}
  src/scan/generic.cpp
  src/scan/ntfs_mft.cpp
  src/scan/wire.cpp
  src/app/elevate.cpp
  src/app/log.cpp
  src/server/http.cpp
  src/server/assets.cpp
  src/win/shell.cpp
  src/res/app.rc)

file(GLOB DS_RC_DEPS CONFIGURE_DEPENDS
  ${CMAKE_SOURCE_DIR}/src/res/app.ico
  ${CMAKE_SOURCE_DIR}/src/res/app.manifest
  ${DS_GEN}/assets.rc
  ${DS_GEN}/assets_index.inc)
set_source_files_properties(src/res/app.rc PROPERTIES OBJECT_DEPENDS "${DS_RC_DEPS}")
set_source_files_properties(src/server/assets.cpp PROPERTIES OBJECT_DEPENDS "${DS_GEN}/assets_index.inc")

target_include_directories(Fathom PRIVATE ${DS_GEN} ${CMAKE_SOURCE_DIR}/src/res)
target_compile_definitions(Fathom PRIVATE
  UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
  _WIN32_WINNT=0x0A00 WINVER=0x0A00 NTDDI_VERSION=0x0A000006
  FATHOM_VERSION="${PROJECT_VERSION}")
target_compile_options(Fathom PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra -Wno-missing-field-initializers>)
target_link_libraries(Fathom PRIVATE ws2_32 mswsock bcrypt crypt32 shell32 shlwapi ole32 advapi32 user32 uuid)
target_link_options(Fathom PRIVATE -municode -static $<$<CONFIG:Release>:-s>)

# 核心逻辑单测（无 Windows API 依赖）
add_executable(test_core tests/test_core.cpp ${DS_CORE})
target_compile_options(test_core PRIVATE -Wall -Wextra)
target_link_options(test_core PRIVATE -static)
