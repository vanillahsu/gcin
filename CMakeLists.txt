# Build:   cmake -S . -B build -DCMAKE_INSTALL_PREFIX=/usr && cmake --build build -j
# Install: DESTDIR=/tmp/stage cmake --install build
#
# GTK immodules go to <libdir>/gtk-N.0/immodules unless overridden. GTK only loads
# them from its own directory, so packagers usually set GCIN_GTK2_IM_DIR and
# GCIN_GTK3_IM_DIR, and GCIN_GTK4_IM_DIR with a prefix other than /usr.
#
# McBopomofo needs fcitx5-mcbopomofo's source tree, so it is off unless asked for:
#   -DGCIN_USE_MCBOPOMOFO=ON -DGCIN_MCBOPOMOFO_SOURCE=/path/to/fcitx5-mcbopomofo
# 好打注音 (Guanyinma) needs chichi77 KeyKey's source tree and cargo, so it is too:
#   -DGCIN_USE_GUANYINMA=ON -DGCIN_GUANYINMA_SOURCE=/path/to/KeyKey
# GCIN_CARGO_ARGS passes cargo more arguments, such as --offline.
#
# Each optional module installs as its own component, so a package of one
# module can install only that module, e.g.
#   DESTDIR=/tmp/stage cmake --install build --component gtk4-im
# The components are anthy, chewing, mcbopomofo, guanyinma, gtk2-im, gtk3-im,
# gtk4-im, qt5-im and qt6-im; everything else is in the component Unspecified.

# 3.20: the LANGUAGE property makes the compiler treat a .cpp file as C (CMP0119)
cmake_minimum_required(VERSION 3.20)

file(READ VERSION.gcin GCIN_VERSION)
string(STRIP "${GCIN_VERSION}" GCIN_VERSION)
project(gcin VERSION ${GCIN_VERSION} LANGUAGES C)

file(READ gcin-version.h GCIN_VERSION_HEADER)
if(NOT GCIN_VERSION_HEADER MATCHES "\"${GCIN_VERSION}\"")
  message(FATAL_ERROR "gcin-version.h does not match VERSION.gcin ${GCIN_VERSION}")
endif()

include(GNUInstallDirs)
include(CheckLanguage)
find_package(PkgConfig REQUIRED)

option(GCIN_USE_XIM "Support the XIM protocol" ON)
option(GCIN_USE_TRAY "System tray support" ON)
option(GCIN_USE_I18N "Translated messages" OFF)
option(GCIN_USE_GCB "gcb, the copy-paste buffer" ON)
option(GCIN_USE_ANTHY "Anthy input method, if found" ON)
option(GCIN_USE_CHEWING "Chewing input method, if libchewing is found" ON)
option(GCIN_USE_MCBOPOMOFO "McBopomofo input method, from GCIN_MCBOPOMOFO_SOURCE" OFF)
option(GCIN_USE_GUANYINMA "Guanyinma (好打注音), from GCIN_GUANYINMA_SOURCE" OFF)
option(GCIN_USE_INDICATOR "App indicator tray, if found" ON)
option(GCIN_USE_GTK2_IM "GTK+ 2 immodule, if found" ON)
option(GCIN_USE_GTK3_IM "GTK+ 3 immodule, if found" ON)
option(GCIN_USE_GTK4_IM "GTK 4 immodule, if found" ON)
option(GCIN_USE_QT5 "Qt5 immodule, if found" ON)
option(GCIN_USE_QT6 "Qt6 immodule, if found" ON)
option(GCIN_USE_WAYLAND "Native Wayland input-method-v2 bridge" OFF)
option(GCIN_DOC_VERSION_DIR "Put docs in doc/gcin-<version>, not doc/gcin" ON)
option(GCIN_DEBUG "Debug messages and abort on fatal errors" OFF)
option(GCIN_HARDENING "Stack protector, FORTIFY_SOURCE, RELRO and PIE" ON)

set(GCIN_LIB_DIR "${CMAKE_INSTALL_FULL_LIBDIR}/gcin" CACHE PATH "Runtime directory of gcin's shared libraries")
set(GCIN_MCBOPOMOFO_SOURCE "" CACHE PATH "fcitx5-mcbopomofo source tree, for GCIN_USE_MCBOPOMOFO")
set(GCIN_GUANYINMA_SOURCE "" CACHE PATH "chichi77 KeyKey source tree, for GCIN_USE_GUANYINMA")
set(GCIN_CARGO_ARGS "--locked" CACHE STRING "More arguments of cargo build, for GCIN_USE_GUANYINMA")
set(GCIN_GTK2_IM_DIR "${CMAKE_INSTALL_FULL_LIBDIR}/gtk-2.0/immodules" CACHE PATH "Install directory of the GTK+ 2 immodule")
set(GCIN_GTK3_IM_DIR "${CMAKE_INSTALL_FULL_LIBDIR}/gtk-3.0/immodules" CACHE PATH "Install directory of the GTK+ 3 immodule")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

set(GCIN_DATA_DIR "${CMAKE_INSTALL_FULL_DATADIR}/gcin")
set(GCIN_TABLE_DIR "${GCIN_DATA_DIR}/table")
set(GCIN_SCRIPT_DIR "${GCIN_DATA_DIR}/script")
set(GCIN_ICON_DIR "${CMAKE_INSTALL_FULL_DATADIR}/icons/gcin")
if(GCIN_DOC_VERSION_DIR)
  set(GCIN_DOC_DIR "${CMAKE_INSTALL_FULL_DATADIR}/doc/gcin-${GCIN_VERSION}")
else()
  set(GCIN_DOC_DIR "${CMAKE_INSTALL_FULL_DATADIR}/doc/gcin")
endif()

# Most .cpp files here are C: Unix builds compile them as gnu99.
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
# Debian's CMake defaults this to ON; install shared libraries executable, as elsewhere
set(CMAKE_INSTALL_SO_NO_EXE OFF)

# The phrase tables store a negative length in a plain char.
add_compile_options(-fsigned-char)

if(GCIN_HARDENING)
  include(CheckCCompilerFlag)
  include(CheckPIESupported)
  check_pie_supported()
  check_c_compiler_flag(-fstack-protector-strong GCIN_HAVE_STACK_PROTECTOR)
  if(GCIN_HAVE_STACK_PROTECTOR)
    add_compile_options(-fstack-protector-strong)
  endif()
  # FORTIFY_SOURCE needs optimization
  add_compile_options("$<$<NOT:$<CONFIG:Debug>>:-U_FORTIFY_SOURCE;-D_FORTIFY_SOURCE=2>")
  if(NOT APPLE)
    add_link_options(LINKER:-z,relro LINKER:-z,now)
  endif()
endif()
if(APPLE)
  add_link_options(LINKER:-undefined,dynamic_lookup)
else()
  add_link_options(LINKER:--as-needed)
endif()

# Only targets that load gcin's own libraries need to find them at run time.
function(gcin_uses_private_libs target)
  set_target_properties(${target} PROPERTIES INSTALL_RPATH "${GCIN_LIB_DIR}")
endfunction()

macro(gcin_c_sources)
  set_source_files_properties(${ARGN} PROPERTIES LANGUAGE C)
endmacro()

set(GCIN_FREEBSD 0)
set(GCIN_MAC_OS 0)
if(CMAKE_SYSTEM_NAME MATCHES "BSD|Darwin")
  set(GCIN_FREEBSD 1)
endif()
if(APPLE)
  set(GCIN_MAC_OS 1)
endif()
if(GCIN_DEBUG)
  set(GCIN_DEBUG_VALUE 1)
else()
  set(GCIN_DEBUG_VALUE 0)
endif()

pkg_check_modules(GTK REQUIRED IMPORTED_TARGET gtk+-3.0)
pkg_check_modules(X11 REQUIRED IMPORTED_TARGET x11)
pkg_check_modules(XTST REQUIRED IMPORTED_TARGET xtst)

# ---- settings shared by the daemon, its modules and the tools
add_library(gcin_settings INTERFACE)
target_include_directories(gcin_settings INTERFACE
  ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/IMdkit/include ${CMAKE_SOURCE_DIR}/im-client)
target_compile_definitions(gcin_settings INTERFACE
  DEBUG=${GCIN_DEBUG_VALUE} FREEBSD=${GCIN_FREEBSD} MAC_OS=${GCIN_MAC_OS}
  GCIN_TABLE_DIR="${GCIN_TABLE_DIR}"
  GCIN_OGG_DIR="${GCIN_DATA_DIR}/ogg"
  DOC_DIR="${GCIN_DOC_DIR}"
  GCIN_ICON_DIR="${GCIN_ICON_DIR}"
  GCIN_SCRIPT_DIR="${GCIN_SCRIPT_DIR}"
  GCIN_BIN_DIR="${CMAKE_INSTALL_FULL_BINDIR}"
  SYS_ICON_DIR="${CMAKE_INSTALL_FULL_DATADIR}/icons")
target_link_libraries(gcin_settings INTERFACE PkgConfig::GTK PkgConfig::X11 ${CMAKE_DL_LIBS} m)

if(GCIN_USE_XIM)
  target_compile_definitions(gcin_settings INTERFACE USE_XIM=1)
endif()
if(GCIN_USE_TRAY)
  target_compile_definitions(gcin_settings INTERFACE TRAY_ENABLED=1)
endif()
if(GCIN_USE_I18N)
  # gettext is in libc on glibc, and in libintl on the BSDs
  find_package(Intl REQUIRED)
  target_compile_definitions(gcin_settings INTERFACE GCIN_i18n_message=1)
  target_include_directories(gcin_settings INTERFACE ${Intl_INCLUDE_DIRS})
  target_link_libraries(gcin_settings INTERFACE ${Intl_LIBRARIES})
endif()
target_compile_definitions(gcin_settings INTERFACE USE_TSIN=1)
if(GCIN_USE_GCB)
  target_compile_definitions(gcin_settings INTERFACE USE_GCB=1)
endif()

# The indicator libraries are opened at run time, so only their headers are needed.
set(GCIN_HAVE_INDICATOR OFF)
if(GCIN_USE_INDICATOR AND GCIN_USE_TRAY)
  pkg_check_modules(APPINDICATOR QUIET appindicator3-0.1)
  pkg_check_modules(AYATANA_INDICATOR QUIET ayatana-appindicator3-0.1)
  if(AYATANA_INDICATOR_FOUND)
    target_compile_definitions(gcin_settings INTERFACE USE_AY_INDICATOR=1)
    target_include_directories(gcin_settings INTERFACE ${AYATANA_INDICATOR_INCLUDE_DIRS})
    set(GCIN_HAVE_INDICATOR ON)
  endif()
  if(APPINDICATOR_FOUND)
    target_compile_definitions(gcin_settings INTERFACE USE_INDICATOR=1)
    target_include_directories(gcin_settings INTERFACE ${APPINDICATOR_INCLUDE_DIRS})
    set(GCIN_HAVE_INDICATOR ON)
  endif()
endif()

# ---- client library, linked into every application through an immodule
set(CLIENT_SOURCES im-client/gcin-im-client.cpp im-addr.cpp gcin-conf.cpp util.cpp gcin-crypt.cpp)
gcin_c_sources(${CLIENT_SOURCES})
add_library(gcin-im-client SHARED ${CLIENT_SOURCES})
set_target_properties(gcin-im-client PROPERTIES
  VERSION 1.2.5 SOVERSION 1 LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/im-client)
target_include_directories(gcin-im-client PRIVATE
  im-client ${CMAKE_SOURCE_DIR} IMdkit/include)
target_compile_definitions(gcin-im-client PRIVATE
  CLIENT_LIB=1 DEBUG=${GCIN_DEBUG_VALUE} FREEBSD=${GCIN_FREEBSD} MAC_OS=${GCIN_MAC_OS}
  GCIN_BIN_DIR="${CMAKE_INSTALL_FULL_BINDIR}" GCIN_TABLE_DIR="${GCIN_TABLE_DIR}")
target_link_libraries(gcin-im-client PRIVATE PkgConfig::GTK PkgConfig::X11)
install(TARGETS gcin-im-client LIBRARY DESTINATION ${GCIN_LIB_DIR} NAMELINK_COMPONENT Unspecified)

# ---- XIM protocol library
if(GCIN_USE_XIM)
  add_library(Ximd STATIC
    IMdkit/lib/IMConn.c IMdkit/lib/IMMethod.c IMdkit/lib/FrameMgr.c IMdkit/lib/i18nIMProto.c
    IMdkit/lib/i18nAttr.c IMdkit/lib/i18nMethod.c IMdkit/lib/i18nUtil.c IMdkit/lib/i18nPtHdr.c
    IMdkit/lib/i18nIc.c IMdkit/lib/i18nClbk.c IMdkit/lib/i18nX.c)
  target_include_directories(Ximd PRIVATE IMdkit/include)
  target_compile_definitions(Ximd PRIVATE XIM_t TRANS_SERVER)
  target_compile_options(Ximd PRIVATE -fno-strength-reduce)
  target_link_libraries(Ximd PUBLIC PkgConfig::X11)
endif()

# ---- libraries of the daemon. Their undefined symbols come from the gcin executable.
function(gcin_daemon_library name)
  gcin_c_sources(${ARGN})
  add_library(${name} SHARED ${ARGN})
  set_target_properties(${name} PROPERTIES PREFIX "")
  target_link_libraries(${name} PRIVATE gcin_settings)
  install(TARGETS ${name} LIBRARY DESTINATION ${GCIN_LIB_DIR})
endfunction()

gcin_daemon_library(gcin1 win-message.cpp win-sym.cpp win-inmd-switch.cpp pinyin.cpp
  win-pho-near.cpp win-kbm.cpp gcin-module.cpp pho2pinyin.cpp)
gcin_daemon_library(gcin2 t2s-lookup.cpp)

# ---- the daemon
set(GCIN_SOURCES
  gcin.cpp eve.cpp util.cpp gcin-conf.cpp gcin-settings.cpp locale.cpp gcin-icon.cpp about.cpp
  html-browser.cpp gcin-exec-script.cpp pho-play.cpp cache.cpp phrase-save-menu.cpp
  win-pho.cpp pho.cpp pho-util.cpp pho-sym.cpp table-update.cpp pho-dbg.cpp
  gtab.cpp win-gtab.cpp gtab-util.cpp gtab-list.cpp gtab-buf.cpp
  gcin-common.cpp phrase.cpp t2s-lookup.cpp gtab-use-count.cpp win-save-phrase.cpp unix-exec.cpp
  pho-kbm-name.cpp statistic.cpp tsin-scan.cpp gcin-module.cpp lang.cpp gcin-module-cb.cpp
  gtab-init.cpp fullchar.cpp gtab-tsin-fname.cpp win-screen-status.cpp en-miss-cand.cpp
  im-addr.cpp im-dispatch.cpp im-srv.cpp gcin-crypt.cpp)
list(REMOVE_ITEM GCIN_SOURCES t2s-lookup.cpp) # lives in gcin2
if(GCIN_USE_XIM)
  list(APPEND GCIN_SOURCES IC.cpp)
endif()
if(GCIN_USE_TRAY)
  list(APPEND GCIN_SOURCES tray.cpp eggtrayicon.cpp tray-win32.cpp)
endif()
list(APPEND GCIN_SOURCES tsin.cpp tsin-util.cpp win0.cpp win1.cpp tsin-parse.cpp)
if(GCIN_USE_GCB)
  list(APPEND GCIN_SOURCES gcb.cpp)
endif()
if(GCIN_HAVE_INDICATOR)
  list(APPEND GCIN_SOURCES tray-indicator.cpp)
endif()
gcin_c_sources(${GCIN_SOURCES})

add_executable(gcin ${GCIN_SOURCES} gtk_bug_fix.c)
target_link_libraries(gcin PRIVATE gcin_settings gcin1 gcin2 PkgConfig::XTST)
gcin_uses_private_libs(gcin)
if(GCIN_USE_XIM)
  target_link_libraries(gcin PRIVATE Ximd)
endif()

# ---- tools. They share objects through a static library, so each links only what it uses.
set(TOOL_COMMON_SOURCES
  util.cpp gcin-conf.cpp gcin-settings.cpp locale.cpp gcin-icon.cpp pho-util.cpp pho-sym.cpp
  tsin-util.cpp gcin-send.cpp table-update.cpp gcin-common.cpp pho-dbg.cpp pho2pinyin.cpp
  pinyin.cpp lang.cpp gtab-list.cpp gtab-init.cpp fullchar.cpp gtab-tsin-fname.cpp unix-exec.cpp
  gtab-util.cpp pho-lookup.cpp gtab-dbg.cpp html-browser.cpp gcin-setup-list.cpp
  gcin-setup-pho.cpp about.cpp gcin-tools-appearance.cpp gcin-setup-gtab.cpp
  gcin-exec-script.cpp pho-kbm-name.cpp gcin-module-cb.cpp pho-kbd-util.cpp)
gcin_c_sources(${TOOL_COMMON_SOURCES})
add_library(gcin_tool_common STATIC ${TOOL_COMMON_SOURCES})
target_link_libraries(gcin_tool_common PUBLIC gcin_settings)

function(gcin_tool name)
  cmake_parse_arguments(ARG "CLIENT;INSTALL" "" "SOURCES;LIBS" ${ARGN})
  if(NOT ARG_SOURCES)
    set(ARG_SOURCES ${name}.cpp)
  endif()
  gcin_c_sources(${ARG_SOURCES})
  add_executable(${name} ${ARG_SOURCES})
  target_link_libraries(${name} PRIVATE gcin_tool_common ${ARG_LIBS})
  if(ARG_CLIENT)
    target_link_libraries(${name} PRIVATE gcin-im-client)
    gcin_uses_private_libs(${name})
  endif()
  if(ARG_INSTALL)
    install(TARGETS ${name} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  endif()
endfunction()

gcin_tool(tslearn CLIENT INSTALL)
gcin_tool(ts-edit CLIENT INSTALL)
gcin_tool(juyin-learn INSTALL)
# gcin2.so needs symbols from these objects, which a static library would not supply
gcin_tool(sim2trad INSTALL LIBS gcin2 SOURCES sim2trad.cpp util.cpp locale.cpp gcin-conf.cpp gcin-icon.cpp)
gcin_uses_private_libs(sim2trad)
gcin_tool(gcin-tools CLIENT INSTALL)
gcin_tool(phoa2d CLIENT INSTALL)
gcin_tool(phod2a INSTALL)
gcin_tool(tsa2d32 CLIENT INSTALL)
gcin_tool(gtab-db-gen CLIENT INSTALL)
gcin_tool(tsd2a32 INSTALL)
gcin_tool(gcin2tab INSTALL)
gcin_tool(gtab-merge INSTALL)
gcin_tool(gcin-gb-toggle CLIENT INSTALL)
gcin_tool(gcin-kbm-toggle CLIENT INSTALL)
gcin_tool(gcin-exit CLIENT INSTALL)
gcin_tool(gcin-message CLIENT INSTALL)
gcin_tool(tsin2gtab-phrase INSTALL)
gcin_tool(txt2gtab-phrase INSTALL)
gcin_tool(kbmcv)
gcin_tool(pin-juyin)
gcin_tool(t2s-file SOURCES data/t2s-file.c)
gcin_tool(extr1 SOURCES data/extr1.c)

install(TARGETS gcin RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# The tools choose their behavior from the name they are called by.
foreach(pair "trad2sim:sim2trad" "ts-edit-en:ts-edit")
  string(REPLACE ":" ";" pair "${pair}")
  list(GET pair 0 link)
  list(GET pair 1 target)
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E create_symlink ${target} ${CMAKE_BINARY_DIR}/${link})
  install(CODE "file(CREATE_LINK ${target} \"\$ENV{DESTDIR}${CMAKE_INSTALL_FULL_BINDIR}/${link}\" SYMBOLIC)")
endforeach()

# ---- modules loaded by the daemon
# gcin_module(name [COMPONENT component] sources...)
function(gcin_module name)
  cmake_parse_arguments(PARSE_ARGV 1 GM "" "COMPONENT" "")
  if(NOT GM_COMPONENT)
    set(GM_COMPONENT Unspecified)
  endif()
  gcin_c_sources(${GM_UNPARSED_ARGUMENTS})
  add_library(${name} MODULE ${GM_UNPARSED_ARGUMENTS})
  set_target_properties(${name} PROPERTIES
    PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/modules)
  target_link_libraries(${name} PRIVATE gcin_settings)
  install(TARGETS ${name} LIBRARY DESTINATION ${GCIN_LIB_DIR} COMPONENT ${GM_COMPONENT})
endfunction()

gcin_module(intcode-module modules/intcode.cpp modules/win-int.cpp)
set(GCIN_HAVE_ANTHY OFF)
if(GCIN_USE_ANTHY)
  # anthy-unicode is the maintained fork; Debian still ships only anthy
  pkg_search_module(ANTHY QUIET IMPORTED_TARGET anthy-unicode anthy)
  if(ANTHY_FOUND)
    gcin_module(anthy-module COMPONENT anthy modules/anthy.cpp modules/anthy-conf.cpp modules/gcin-setup-anthy.cpp)
    target_link_libraries(anthy-module PRIVATE PkgConfig::ANTHY)
    target_compile_definitions(anthy-module PRIVATE GCIN_MODULE=1)
    target_compile_definitions(intcode-module PRIVATE GCIN_MODULE=1)
    set(GCIN_HAVE_ANTHY ON)
  endif()
endif()
set(GCIN_HAVE_CHEWING OFF)
if(GCIN_USE_CHEWING)
  pkg_check_modules(CHEWING QUIET IMPORTED_TARGET chewing)
  if(CHEWING_FOUND)
    gcin_module(chewing-module COMPONENT chewing modules/chewing.cpp modules/chewing-conf.cpp modules/gcin-setup-chewing.cpp)
    target_link_libraries(chewing-module PRIVATE PkgConfig::CHEWING)
    set(GCIN_HAVE_CHEWING ON)
  endif()
endif()

# McBopomofo (小麥注音) is built from fcitx5-mcbopomofo's source tree, which has
# its engine and tables; fcitx itself is not needed. Asked for, it must build:
# a missing source tree or library is an error, not a module left out.
set(GCIN_HAVE_MCBOPOMOFO OFF)
if(NOT GCIN_USE_MCBOPOMOFO AND GCIN_MCBOPOMOFO_SOURCE)
  message(WARNING "GCIN_MCBOPOMOFO_SOURCE is set but GCIN_USE_MCBOPOMOFO is OFF; McBopomofo is not built")
endif()
if(GCIN_USE_MCBOPOMOFO)
  set(MCB "${GCIN_MCBOPOMOFO_SOURCE}")
  if(NOT MCB)
    message(FATAL_ERROR "GCIN_USE_MCBOPOMOFO needs GCIN_MCBOPOMOFO_SOURCE, a fcitx5-mcbopomofo source tree")
  endif()
  if(NOT EXISTS "${MCB}/src/KeyHandler.cpp" OR NOT EXISTS "${MCB}/data/data.txt")
    message(FATAL_ERROR "GCIN_MCBOPOMOFO_SOURCE=${MCB} is not a fcitx5-mcbopomofo source tree")
  endif()
  enable_language(CXX)
  pkg_check_modules(MCB_DEPS REQUIRED IMPORTED_TARGET icu-uc icu-i18n json-c fmt)

  file(GLOB MCB_SOURCES CONFIGURE_DEPENDS
    "${MCB}/src/Engine/*.cpp" "${MCB}/src/Engine/gramambular2/*.cpp" "${MCB}/src/Engine/Mandarin/*.cpp"
    "${MCB}/src/ChineseNumbers/*.cpp" "${MCB}/src/RomanNumbers/*.cpp" "${MCB}/src/Big5Utils/*.cpp"
    "${MCB}/src/BopomofoBraille/src/*.cpp" "${MCB}/src/BopomofoBraille/src/Tokens/*.cpp")
  list(FILTER MCB_SOURCES EXCLUDE REGEX "(Test|_test|Benchmark|EngineProfile)\\.cpp$")
  # McBopomofoLib of fcitx5-mcbopomofo, without McBopomofo.cpp, which is the fcitx addon
  foreach(f KeyHandler InputState LanguageModelLoader InputMacro NumberInputHelper
            IcuTransformInputHelper DictionaryService TimestampedPath Log)
    list(APPEND MCB_SOURCES "${MCB}/src/${f}.cpp")
  endforeach()
  add_library(mcbopomofo-engine STATIC ${MCB_SOURCES}
    modules/mcbopomofo/fcitx-shim/fcitx-shim.cpp modules/mcbopomofo/mcbopomofo-core.cpp)
  # nothing of it is exported from the module but mcbopomofo.cpp's functions
  set_target_properties(mcbopomofo-engine PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
  # the shim's fcitx-utils headers come before any of fcitx
  target_include_directories(mcbopomofo-engine BEFORE PRIVATE
    modules/mcbopomofo/fcitx-shim "${MCB}/src" "${MCB}/src/Engine" "${MCB}/src/BopomofoBraille/include")
  target_compile_options(mcbopomofo-engine PRIVATE -w)
  target_link_libraries(mcbopomofo-engine PUBLIC PkgConfig::MCB_DEPS)

  set(MCB_MODULE_SOURCES modules/mcbopomofo/mcbopomofo.cpp modules/mcbopomofo/mcbopomofo-conf.cpp
    modules/mcbopomofo/gcin-setup-mcbopomofo.cpp)
  add_library(mcbopomofo-module MODULE ${MCB_MODULE_SOURCES})
  gcin_c_sources(${MCB_MODULE_SOURCES})
  set_target_properties(mcbopomofo-module PROPERTIES
    PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/modules LINKER_LANGUAGE CXX)
  target_compile_definitions(mcbopomofo-module PRIVATE
    GCIN_MCBOPOMOFO_DATA_DIR="${GCIN_DATA_DIR}/mcbopomofo")
  target_include_directories(mcbopomofo-module PRIVATE modules/mcbopomofo)
  target_link_libraries(mcbopomofo-module PRIVATE gcin_settings mcbopomofo-engine)
  install(TARGETS mcbopomofo-module LIBRARY DESTINATION ${GCIN_LIB_DIR} COMPONENT mcbopomofo)

  # the names fcitx5-mcbopomofo installs them under, which LanguageModelLoader looks for
  foreach(f data data-plain-bpmf associated-phrases-v2 bpmfvs-pua bpmfvs-variants)
    install(FILES "${MCB}/data/${f}.txt" RENAME "mcbopomofo-${f}.txt"
      DESTINATION ${CMAKE_INSTALL_DATADIR}/gcin/mcbopomofo/data COMPONENT mcbopomofo)
  endforeach()
  install(FILES "${MCB}/data/dictionary_service.json" RENAME mcbopomofo-dictionary-service.json
    DESTINATION ${CMAKE_INSTALL_DATADIR}/gcin/mcbopomofo/data COMPONENT mcbopomofo)
  install(FILES "${MCB}/data/32x32/apps/fcitx_mcbopomofo.png" RENAME mcbopomofo.png
    DESTINATION ${GCIN_ICON_DIR} COMPONENT mcbopomofo)
  set(GCIN_HAVE_MCBOPOMOFO ON)
endif()

# 好打注音 is Guanyinma's, the Rust input core of chichi77 KeyKey (琦琦輸入法).
# Cargo builds it from KeyKey's source tree into a static library, and its model,
# KeyKey.db, is installed from there. Asked for, it must build.
set(GCIN_HAVE_GUANYINMA OFF)
if(NOT GCIN_USE_GUANYINMA AND GCIN_GUANYINMA_SOURCE)
  message(WARNING "GCIN_GUANYINMA_SOURCE is set but GCIN_USE_GUANYINMA is OFF; Guanyinma is not built")
endif()
if(GCIN_USE_GUANYINMA)
  set(GY "${GCIN_GUANYINMA_SOURCE}")
  if(NOT GY)
    message(FATAL_ERROR "GCIN_USE_GUANYINMA needs GCIN_GUANYINMA_SOURCE, a chichi77 KeyKey source tree")
  endif()
  set(GY_CORE "${GY}/Source/Guanyinma")
  set(GY_MODEL "${GY}/Source/Distributions/Takao/CookedDatabase/KeyKey.db")
  if(NOT EXISTS "${GY_CORE}/Cargo.toml" OR NOT EXISTS "${GY_CORE}/include/guanyinma.h" OR NOT EXISTS "${GY_MODEL}")
    message(FATAL_ERROR "GCIN_GUANYINMA_SOURCE=${GY} is not a chichi77 KeyKey source tree with Guanyinma")
  endif()
  find_program(GCIN_CARGO cargo)
  if(NOT GCIN_CARGO)
    message(FATAL_ERROR "GCIN_USE_GUANYINMA needs cargo, Rust's build tool")
  endif()
  pkg_check_modules(GY_DEPS REQUIRED IMPORTED_TARGET sqlite3 json-c)
  find_package(Threads REQUIRED)

  # cargo runs in the build directory, so that rustup does not install the
  # toolchain KeyKey's rust-toolchain.toml names; any Rust of rust-version will do
  set(GY_TARGET "${CMAKE_BINARY_DIR}/guanyinma")
  set(GY_LIB "${GY_TARGET}/release/${CMAKE_STATIC_LIBRARY_PREFIX}guanyinma${CMAKE_STATIC_LIBRARY_SUFFIX}")
  file(GLOB GY_SOURCES CONFIGURE_DEPENDS "${GY_CORE}/src/*.rs" "${GY}/Source/Shared/Cangjie*.h")
  add_custom_command(OUTPUT "${GY_LIB}"
    COMMAND ${CMAKE_COMMAND} -E env CARGO_TARGET_DIR=${GY_TARGET}
      ${GCIN_CARGO} build --release ${GCIN_CARGO_ARGS} --manifest-path "${GY_CORE}/Cargo.toml"
    DEPENDS ${GY_SOURCES} "${GY_CORE}/Cargo.toml" "${GY_CORE}/Cargo.lock" "${GY_CORE}/build.rs"
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
    COMMENT "Building Guanyinma with cargo" USES_TERMINAL VERBATIM)
  add_custom_target(guanyinma-core DEPENDS "${GY_LIB}")

  gcin_module(guanyinma-module COMPONENT guanyinma modules/guanyinma.cpp modules/guanyinma-conf.cpp modules/gcin-setup-guanyinma.cpp)
  add_dependencies(guanyinma-module guanyinma-core)
  target_include_directories(guanyinma-module PRIVATE "${GY_CORE}/include")
  target_compile_definitions(guanyinma-module PRIVATE GCIN_GUANYINMA_DATA_DIR="${GCIN_DATA_DIR}/guanyinma")
  target_link_libraries(guanyinma-module PRIVATE "${GY_LIB}" PkgConfig::GY_DEPS Threads::Threads ${CMAKE_DL_LIBS} m)
  # nothing of Rust's is exported from the module
  include(CheckLinkerFlag)
  check_linker_flag(C "-Wl,--exclude-libs,ALL" GCIN_LINKER_EXCLUDE_LIBS)
  if(GCIN_LINKER_EXCLUDE_LIBS)
    target_link_options(guanyinma-module PRIVATE "-Wl,--exclude-libs,ALL")
  endif()

  install(FILES "${GY_MODEL}" DESTINATION ${CMAKE_INSTALL_DATADIR}/gcin/guanyinma COMPONENT guanyinma)
  install(FILES modules/guanyinma.png DESTINATION ${GCIN_ICON_DIR} COMPONENT guanyinma)
  # the notices its binary distribution must carry
  install(FILES "${GY}/LICENSING.md" "${GY}/LICENSE.txt" DESTINATION ${GCIN_DOC_DIR}/guanyinma
    COMPONENT guanyinma)
  install(DIRECTORY "${GY_CORE}/LICENSES/" DESTINATION ${GCIN_DOC_DIR}/guanyinma/LICENSES
    COMPONENT guanyinma)
  install(FILES "${GY_CORE}/LICENSE.txt" RENAME LICENSE-Guanyinma.txt DESTINATION ${GCIN_DOC_DIR}/guanyinma
    COMPONENT guanyinma)
  set(GCIN_HAVE_GUANYINMA ON)
endif()

# ---- GTK immodules, one source tree built against each GTK
function(gcin_gtk_im name component gtk_target dest)
  add_library(${name} MODULE gtk-im/imgcin.c gtk-im/gtkimcontextgcin.c)
  set_target_properties(${name} PROPERTIES
    PREFIX "" OUTPUT_NAME im-gcin LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/${name})
  target_include_directories(${name} PRIVATE
    gtk-im im-client ${CMAKE_SOURCE_DIR} IMdkit/include)
  target_compile_definitions(${name} PRIVATE
    CLIENT_LIB=1 DEBUG=${GCIN_DEBUG_VALUE} FREEBSD=${GCIN_FREEBSD} MAC_OS=${GCIN_MAC_OS})
  target_link_libraries(${name} PRIVATE gcin-im-client ${gtk_target} PkgConfig::X11)
  gcin_uses_private_libs(${name})
  install(TARGETS ${name} LIBRARY DESTINATION ${dest} COMPONENT ${component})
endfunction()

set(GCIN_HAVE_GTK2_IM OFF)
if(GCIN_USE_GTK2_IM)
  pkg_check_modules(GTK2 QUIET IMPORTED_TARGET gtk+-2.0)
  if(GTK2_FOUND)
    gcin_gtk_im(gtk-im gtk2-im PkgConfig::GTK2 ${GCIN_GTK2_IM_DIR})
    set(GCIN_HAVE_GTK2_IM ON)
  endif()
endif()
if(GCIN_USE_GTK3_IM)
  gcin_gtk_im(gtk3-im gtk3-im PkgConfig::GTK ${GCIN_GTK3_IM_DIR})
endif()

# GTK 4 finds its modules through GIO, which only loads files named lib*.so.
set(GCIN_HAVE_GTK4_IM OFF)
if(GCIN_USE_GTK4_IM)
  pkg_check_modules(GTK4 QUIET IMPORTED_TARGET gtk4)
  if(GTK4_FOUND)
    pkg_get_variable(GTK4_BINARY_VERSION gtk4 gtk_binary_version)
    set(GCIN_GTK4_IM_DIR "${CMAKE_INSTALL_FULL_LIBDIR}/gtk-4.0/${GTK4_BINARY_VERSION}/immodules" CACHE PATH
      "Install directory of the GTK 4 immodule")
    add_library(gtk4-im MODULE gtk4-im/gtkimcontextgcin.c)
    set_target_properties(gtk4-im PROPERTIES
      OUTPUT_NAME im-gcin LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/gtk4-im)
    target_include_directories(gtk4-im PRIVATE im-client)
    target_link_libraries(gtk4-im PRIVATE gcin-im-client PkgConfig::GTK4 PkgConfig::X11)
    gcin_uses_private_libs(gtk4-im)
    install(TARGETS gtk4-im LIBRARY DESTINATION ${GCIN_GTK4_IM_DIR} COMPONENT gtk4-im)
    set(GCIN_HAVE_GTK4_IM ON)
  endif()
endif()

# ---- Qt immodules. They are real C++ and use private Qt headers.
set(GCIN_HAVE_QT5_IM OFF)
set(GCIN_HAVE_QT6_IM OFF)

function(gcin_qt_private_includes qt_gui_target version result)
  get_target_property(dirs ${qt_gui_target} INTERFACE_INCLUDE_DIRECTORIES)
  foreach(dir ${dirs})
    if(EXISTS "${dir}/${version}/QtGui/qpa/qplatforminputcontext.h")
      get_filename_component(parent "${dir}" DIRECTORY)
      set(${result} "${dir}/${version}" "${dir}/${version}/QtGui"
        "${parent}/QtCore/${version}" "${parent}/QtCore/${version}/QtCore" PARENT_SCOPE)
      return()
    endif()
  endforeach()
  set(${result} "" PARENT_SCOPE)
endfunction()

function(gcin_qt_im name dir qt_core qt_gui private_includes dest)
  add_library(${name} MODULE ${ARGN})
  set_target_properties(${name} PROPERTIES
    OUTPUT_NAME gcinplatforminputcontextplugin AUTOMOC ON
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/${dir})
  target_include_directories(${name} PRIVATE ${dir} im-client ${CMAKE_SOURCE_DIR} ${private_includes})
  target_compile_definitions(${name} PRIVATE
    DEBUG=${GCIN_DEBUG_VALUE} QT_SHARED QT_IMMODULE _REENTRANT)
  target_link_libraries(${name} PRIVATE gcin-im-client ${qt_core} ${qt_gui})
  gcin_uses_private_libs(${name})
  install(TARGETS ${name} LIBRARY DESTINATION ${dest} COMPONENT ${name})
endfunction()

if(GCIN_USE_QT5 OR GCIN_USE_QT6)
  check_language(CXX)
  if(CMAKE_CXX_COMPILER)
    enable_language(CXX)
  endif()
endif()

if(GCIN_USE_QT5 AND CMAKE_CXX_COMPILER)
  find_package(Qt5 5.5 QUIET COMPONENTS Core Gui)
  if(Qt5_FOUND)
    gcin_qt_private_includes(Qt5::Gui ${Qt5Gui_VERSION} QT5_PRIVATE)
    if(QT5_PRIVATE)
      get_target_property(QT5_QMAKE Qt5::qmake IMPORTED_LOCATION)
      execute_process(COMMAND ${QT5_QMAKE} -query QT_INSTALL_PLUGINS
        OUTPUT_VARIABLE QT5_PLUGINS OUTPUT_STRIP_TRAILING_WHITESPACE)
      set(GCIN_QT5_IM_DIR "${QT5_PLUGINS}/platforminputcontexts" CACHE PATH "Install directory of the Qt5 immodule")
      gcin_qt_im(qt5-im qt5-im Qt5::Core Qt5::Gui "${QT5_PRIVATE}" ${GCIN_QT5_IM_DIR}
        qt5-im/gcin-qt5.h qt5-im/gcin-qt5.cpp qt5-im/qgcinplatforminputcontext.h qt5-im/gcin-imcontext-qt5.cpp)
      target_compile_definitions(qt5-im PRIVATE QT5)
      set(GCIN_HAVE_QT5_IM ON)
    else()
      message(STATUS "Qt5 private headers not found, skipping the Qt5 immodule")
    endif()
  endif()
endif()

if(GCIN_USE_QT6 AND CMAKE_CXX_COMPILER)
  find_package(Qt6 QUIET COMPONENTS Core Gui)
  if(Qt6_FOUND)
    gcin_qt_private_includes(Qt6::Gui ${Qt6Gui_VERSION} QT6_PRIVATE)
    if(QT6_PRIVATE)
      set(GCIN_QT6_IM_DIR "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}/platforminputcontexts"
        CACHE PATH "Install directory of the Qt6 immodule")
      gcin_qt_im(qt6-im qt6-im Qt6::Core Qt6::Gui "${QT6_PRIVATE}" ${GCIN_QT6_IM_DIR}
        qt6-im/gcin-qt6.h qt6-im/gcin-qt6.cpp qt6-im/qgcinplatforminputcontext.h qt6-im/gcin-imcontext.cpp)
      target_compile_definitions(qt6-im PRIVATE QT6)
      target_compile_features(qt6-im PRIVATE cxx_std_17)
      set(GCIN_HAVE_QT6_IM ON)
    else()
      message(STATUS "Qt6 private headers not found, skipping the Qt6 immodule")
    endif()
  endif()
endif()

# ---- native Wayland input-method-v2 bridge
set(GCIN_HAVE_WAYLAND OFF)
if(GCIN_USE_WAYLAND)
  pkg_check_modules(WAYLAND_DEPS REQUIRED IMPORTED_TARGET wayland-client xkbcommon pangocairo)
  find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)
  set(GCIN_WAYLAND_PROTOCOLS_DIR "${CMAKE_SOURCE_DIR}/wayland/protocols" CACHE PATH
    "Directory holding Wayland protocol XMLs (input-method-unstable-v2, virtual-keyboard-unstable-v1, fractional-scale-v1, viewporter)")

  set(WL_GEN_DIR "${CMAKE_BINARY_DIR}/wayland")
  file(MAKE_DIRECTORY "${WL_GEN_DIR}")
  set(WL_GEN_SOURCES "")
  foreach(proto input-method-unstable-v2 virtual-keyboard-unstable-v1 fractional-scale-v1 viewporter)
    set(xml "${GCIN_WAYLAND_PROTOCOLS_DIR}/${proto}.xml")
    if(NOT EXISTS "${xml}")
      message(FATAL_ERROR "GCIN_USE_WAYLAND needs ${xml} (set GCIN_WAYLAND_PROTOCOLS_DIR)")
    endif()
    set(hdr "${WL_GEN_DIR}/${proto}-client-protocol.h")
    set(src "${WL_GEN_DIR}/${proto}-protocol.c")
    add_custom_command(OUTPUT "${hdr}"
      COMMAND "${WAYLAND_SCANNER}" client-header "${xml}" "${hdr}"
      DEPENDS "${xml}" VERBATIM)
    add_custom_command(OUTPUT "${src}"
      COMMAND "${WAYLAND_SCANNER}" private-code "${xml}" "${src}"
      DEPENDS "${xml}" VERBATIM)
    list(APPEND WL_GEN_SOURCES "${src}" "${hdr}")
  endforeach()

  add_executable(gcin-wayland wayland/gcin-wayland.c wayland/gcin-wayland-popup.c ${WL_GEN_SOURCES})
  target_include_directories(gcin-wayland PRIVATE "${WL_GEN_DIR}" wayland im-client ${CMAKE_SOURCE_DIR})
  target_link_libraries(gcin-wayland PRIVATE gcin-im-client PkgConfig::WAYLAND_DEPS PkgConfig::X11 m)
  gcin_uses_private_libs(gcin-wayland)
  install(TARGETS gcin-wayland RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT wayland)
  install(FILES man/gcin-wayland.1 DESTINATION ${CMAKE_INSTALL_MANDIR}/man1
    PERMISSIONS OWNER_READ GROUP_READ WORLD_READ COMPONENT wayland)
  install(FILES menu/gcin-wayland.service DESTINATION ${CMAKE_INSTALL_DATADIR}/gcin
    PERMISSIONS OWNER_READ GROUP_READ WORLD_READ COMPONENT wayland)
  set(GCIN_HAVE_WAYLAND ON)
endif()

# ---- data tables, generated by the tools above
add_subdirectory(data)

# ---- translations
set(GCIN_HAVE_I18N OFF)
if(GCIN_USE_I18N)
  find_program(MSGFMT msgfmt REQUIRED)
  foreach(locale en_US zh_CN)
    set(gmo ${CMAKE_BINARY_DIR}/po/${locale}/gcin.gmo)
    add_custom_command(OUTPUT ${gmo}
      COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/po/${locale}
      COMMAND ${MSGFMT} -o ${gmo} ${CMAKE_SOURCE_DIR}/po/${locale}/gcin.po
      DEPENDS po/${locale}/gcin.po)
    list(APPEND GMO_FILES ${gmo})
    install(FILES ${gmo} DESTINATION ${CMAKE_INSTALL_LOCALEDIR}/${locale}/LC_MESSAGES RENAME gcin.mo)
  endforeach()
  add_custom_target(translations ALL DEPENDS ${GMO_FILES})
  set(GCIN_HAVE_I18N ON)
endif()

# ---- other files
install(PROGRAMS
  scripts/gcin-user-setup scripts/utf8-edit scripts/gtab.append_prepare
  scripts/html-browser scripts/tsin-gtab-import scripts/tsin-gtab-edit
  DESTINATION ${GCIN_SCRIPT_DIR})

file(GLOB ICON_FILES CONFIGURE_DEPENDS icons/*.png icons/30x30/*.png)
install(FILES ${ICON_FILES} DESTINATION ${GCIN_ICON_DIR})
install(FILES gcin.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/64x64/apps)
install(FILES README.md Changelog.html DESTINATION ${GCIN_DOC_DIR})
install(FILES menu/gcin-tools.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

file(GLOB GCIN_MANPAGES man/*.1)
list(REMOVE_ITEM GCIN_MANPAGES "${CMAKE_SOURCE_DIR}/man/gcin-wayland.1")
install(FILES ${GCIN_MANPAGES} DESTINATION ${CMAKE_INSTALL_MANDIR}/man1
  PERMISSIONS OWNER_READ GROUP_READ WORLD_READ)

message(STATUS "gcin ${GCIN_VERSION}: XIM=${GCIN_USE_XIM} tray=${GCIN_USE_TRAY} indicator=${GCIN_HAVE_INDICATOR} "
  "anthy=${GCIN_HAVE_ANTHY} chewing=${GCIN_HAVE_CHEWING} mcbopomofo=${GCIN_HAVE_MCBOPOMOFO} guanyinma=${GCIN_HAVE_GUANYINMA} gtk2-im=${GCIN_HAVE_GTK2_IM} gtk3-im=${GCIN_USE_GTK3_IM} gtk4-im=${GCIN_HAVE_GTK4_IM} "
  "qt5-im=${GCIN_HAVE_QT5_IM} qt6-im=${GCIN_HAVE_QT6_IM} wayland=${GCIN_HAVE_WAYLAND} i18n=${GCIN_HAVE_I18N}")
