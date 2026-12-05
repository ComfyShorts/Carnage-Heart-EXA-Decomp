# Dear ImGui (MIT licence, https://github.com/ocornut/imgui) for the port's settings
# overlay (src/overlay/, docs/mod-features/settings-overlay.md).
#
# It isn't kept in the repository: configuring downloads the pinned release's files once
# into .deps/imgui-<version> (git-ignored), each checked against the SHA-256 below.
# Offline, without a C++ compiler, or with -DCHEXA_OVERLAY=OFF the port builds without
# the overlay (F1 then does nothing) and says why here.
#
# Defines CHEXA_HAVE_OVERLAY and the chexa_imgui library when the overlay is built.

option(CHEXA_OVERLAY "Build the F1 settings overlay (Dear ImGui, needs a C++ compiler)" ON)

set(IMGUI_VERSION 1.93.1)
set(IMGUI_DIR "${CMAKE_SOURCE_DIR}/.deps/imgui-${IMGUI_VERSION}")
set(IMGUI_URL "https://raw.githubusercontent.com/ocornut/imgui/v${IMGUI_VERSION}")
# file|sha256, taken from the v1.93.1 tag.
set(IMGUI_FILES
  "LICENSE.txt|173506a2d6f7fb67990d257fb2507f188690eca39060c39469ae7bef43aae2a3"
  "imconfig.h|fa91f606da783669ffd485f3f9e0cd0d92cddeac459efce4c2b9327cce7a3233"
  "imgui.cpp|fbfc418629d5e86a9df96aa8dba9a98cd19361d3eb8bce08f5f783b1217c60fe"
  "imgui.h|0c3429ce2ed7a6768c36c03dcae7cac64b4ec76a3fcdfacf804e8f5ae2bec423"
  "imgui_draw.cpp|ddf314f4c712b3cde04d717271d537673b7d1410ff0fb9964deea046aac7c9bb"
  "imgui_internal.h|83f5a016a7bfaf4352bcba31bc18fac6cf07027aeaf2c5e13258de519158a00a"
  "imgui_tables.cpp|21dee187d607398542836721836271ddd94622a49318a272f278caa85db92634"
  "imgui_widgets.cpp|e6b16f4bfaa4c50337d22c20435bed2da52df506429b4223d48c7a1e92277982"
  "imstb_rectpack.h|c2fd035bb5579aaaaf8481501ade939020234426474717c02841729b43fa88ff"
  "imstb_textedit.h|1596ceb3f28e83dbfe690e4bf525e2a77abde8002fae2eb15508c37a8583fca7"
  "imstb_truetype.h|e5d9abe6e4b99ac827d4830330014d766d0cdd85c5b206284a9920ebe7132f8f"
  "backends/imgui_impl_sdl3.cpp|306060dffa276b574f0541194e8e079c1685c29c1095602a3972de0bb23171e7"
  "backends/imgui_impl_sdl3.h|fa184f17d59d31e986df2e827ef964d7b3c28bcba7789643a4aaaed344cb868e"
  "backends/imgui_impl_sdlrenderer3.cpp|039528b1cac2b6a8e272b4f6f9d2f9301ee531e07c49249677558f62d3e009f0"
  "backends/imgui_impl_sdlrenderer3.h|09b1a375f061c97cf0df6d5db9b297d165f2875f8a912e34989118a8a32ce9ec")

set(CHEXA_HAVE_OVERLAY OFF)
if(CHEXA_OVERLAY)
  include(CheckLanguage)
  check_language(CXX)
  if(NOT CMAKE_CXX_COMPILER)
    message(STATUS "Settings overlay: no C++ compiler found, building without it (install g++)")
  else()
    set(_imgui_ok ON)
    foreach(_entry IN LISTS IMGUI_FILES)
      string(REPLACE "|" ";" _entry "${_entry}")
      list(GET _entry 0 _file)
      list(GET _entry 1 _sha)
      set(_dest "${IMGUI_DIR}/${_file}")
      if(EXISTS "${_dest}")
        file(SHA256 "${_dest}" _have)
        if(NOT _have STREQUAL _sha)
          file(REMOVE "${_dest}")
        endif()
      endif()
      if(NOT EXISTS "${_dest}")
        message(STATUS "Settings overlay: downloading Dear ImGui ${IMGUI_VERSION} ${_file}")
        file(DOWNLOAD "${IMGUI_URL}/${_file}" "${_dest}.part" EXPECTED_HASH SHA256=${_sha}
             STATUS _st TLS_VERIFY ON)
        list(GET _st 0 _code)
        if(_code EQUAL 0)
          file(RENAME "${_dest}.part" "${_dest}")
        else()
          file(REMOVE "${_dest}.part")
          message(STATUS "Settings overlay: can't download ${_file} (${_st}), building without it")
          set(_imgui_ok OFF)
          break()
        endif()
      endif()
    endforeach()
    if(_imgui_ok)
      enable_language(CXX)
      set(CMAKE_CXX_STANDARD 11)
      set(CMAKE_CXX_STANDARD_REQUIRED ON)
      # The 32-bit Linux build needs the 32-bit libstdc++ (lib32stdc++-dev, which
      # tools/setup_pc_deps.sh unpacks): check it links before relying on it.
      include(CheckCXXSourceCompiles)
      check_cxx_source_compiles("#include <string>\nint main(){std::string s(\"x\");return (int)s.size()-1;}"
                                CHEXA_CXX_LINKS)
      if(CHEXA_CXX_LINKS)
        set(CHEXA_HAVE_OVERLAY ON)
      else()
        message(STATUS "Settings overlay: the C++ compiler can't link (32-bit libstdc++ missing? "
                       "run tools/setup_pc_deps.sh again), building without it")
      endif()
    endif()
  endif()
endif()

if(CHEXA_HAVE_OVERLAY)
  message(STATUS "Settings overlay: Dear ImGui ${IMGUI_VERSION} (${IMGUI_DIR})")
  add_library(chexa_imgui STATIC
    ${IMGUI_DIR}/imgui.cpp ${IMGUI_DIR}/imgui_draw.cpp ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp ${IMGUI_DIR}/backends/imgui_impl_sdlrenderer3.cpp)
  target_include_directories(chexa_imgui SYSTEM PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
  # No imgui.ini next to the exe: the overlay keeps its own settings in settings.ini.
  target_compile_definitions(chexa_imgui PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS)
  if(CMAKE_SIZEOF_VOID_P EQUAL 4)
    target_compile_options(chexa_imgui PRIVATE -msse2 -mfpmath=sse)
  endif()
  if(TARGET SDL3::SDL3-static)
    target_link_libraries(chexa_imgui PUBLIC SDL3::SDL3-static)
  else()
    target_link_libraries(chexa_imgui PUBLIC SDL3::SDL3)
  endif()
endif()
