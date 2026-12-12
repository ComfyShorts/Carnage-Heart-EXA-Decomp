# ENet (MIT licence, https://github.com/lsalzman/enet): the UDP library under the port's
# network transport (src/platform/net/, docs/mod-features/network-play-pc.md).
#
# Like Dear ImGui (cmake/imgui.cmake) it isn't kept in the repository: configuring
# downloads the pinned release's files once into .deps/enet-<version> (git-ignored),
# each checked against the SHA-256 below. Offline, or with -DCHEXA_NETWORK=OFF, the port
# builds without it: the transport's functions then answer "not available".
#
# Defines CHEXA_HAVE_ENET and the chexa_enet library when ENet is built.

option(CHEXA_NETWORK "Build the network transport (ENet) for Network Play between PCs" ON)

set(ENET_VERSION 1.3.18)
set(ENET_DIR "${CMAKE_SOURCE_DIR}/.deps/enet-${ENET_VERSION}")
set(ENET_URL "https://raw.githubusercontent.com/lsalzman/enet/v${ENET_VERSION}")
# file|sha256, taken from the v1.3.18 tag.
set(ENET_FILES
  "LICENSE|a29cd246638974da7c6edf423a0a69d4a6f7d759940b7cfa9a2bc3442ac3834c"
  "callbacks.c|0d42c2a191c7d22ed0da2b14617b958cce2efd2a185b3aef9fe51a0fb6704ba2"
  "compress.c|6af9da787bf5aaeb44befcf4e4a822d6e4d0972279bac73004f628bf06788774"
  "host.c|396e27689fe5ad6cc88d3a96fb93fa274f951663fe2f627391ab8f48a6d95830"
  "list.c|c5350bfa7b7d3cc49fa4b2ebab92e359995e4b1ca47c2c17b0fa338dad87e5a4"
  "packet.c|cfa444c3bf8460a1a14909166b08efc2cf82112b4368011814396d6d09a3bce7"
  "peer.c|a967be4d6b03e8059838587f6f0e13fe092109121f51bec4ed039721ddc1a157"
  "protocol.c|5f9bf575cef8c36a24687e4f4c2fd2f2d2f57232350816376a18f50b4a328095"
  "unix.c|eb901bc255150fdf867b4a71419b1b233e5bb0858abf298da282320a2fa02045"
  "win32.c|bf36d2239b6fe5c779d84605c44f0fbeb48330a0a8ea26006a1af0c7ee7cb6f0"
  "include/enet/enet.h|1780a6ecc27574a207438639869573f4e417bffc9c95f48a95837a887fad9acf"
  "include/enet/callbacks.h|20b3d8834bd19b77d9e8b6bcef4cd6fccb9875a4c1cdb0e5f7881b1b285c8d16"
  "include/enet/list.h|845120efb4ad1633eb2f61c8d8f5529b33de2170152779bc6046ac0453cab46b"
  "include/enet/protocol.h|32de2a7e94e7dcfdf1b9fae2e4cde44f2e44ef49e9a1c4a9dac2165289da281f"
  "include/enet/time.h|808d5c402c908c14afd0df385855a1b8713e5f69a04008c341a70928647d3e6e"
  "include/enet/types.h|543482db06a0086983641f550effec827e0ccf722667d4e1956cc92cb074dca6"
  "include/enet/unix.h|c37171b9f5f37e813059f6e37f247d32ae96037b6f2165d743fc757c6ea80c83"
  "include/enet/utility.h|5f9f3b9f5110d6a0e4be94bcf7950031985c278b49c922f637074e30784fc392"
  "include/enet/win32.h|4d16a2c8301570fc54264bfe7bfb4b8bdbf86e2a1d8a6e047633e6fd79d4964f")

set(CHEXA_HAVE_ENET OFF)
if(CHEXA_NETWORK)
  set(_enet_ok ON)
  foreach(_entry IN LISTS ENET_FILES)
    string(REPLACE "|" ";" _entry "${_entry}")
    list(GET _entry 0 _file)
    list(GET _entry 1 _sha)
    set(_dest "${ENET_DIR}/${_file}")
    if(EXISTS "${_dest}")
      file(SHA256 "${_dest}" _have)
      if(NOT _have STREQUAL _sha)
        file(REMOVE "${_dest}")
      endif()
    endif()
    if(NOT EXISTS "${_dest}")
      message(STATUS "Network: downloading ENet ${ENET_VERSION} ${_file}")
      file(DOWNLOAD "${ENET_URL}/${_file}" "${_dest}.part" EXPECTED_HASH SHA256=${_sha}
           STATUS _st TLS_VERIFY ON)
      list(GET _st 0 _code)
      if(_code EQUAL 0)
        file(RENAME "${_dest}.part" "${_dest}")
      else()
        file(REMOVE "${_dest}.part")
        message(STATUS "Network: can't download ${_file} (${_st}), building without Network Play")
        set(_enet_ok OFF)
        break()
      endif()
    endif()
  endforeach()
  if(_enet_ok)
    set(CHEXA_HAVE_ENET ON)
  endif()
endif()

if(CHEXA_HAVE_ENET)
  message(STATUS "Network: ENet ${ENET_VERSION} (${ENET_DIR})")
  add_library(chexa_enet STATIC
    ${ENET_DIR}/callbacks.c ${ENET_DIR}/compress.c ${ENET_DIR}/host.c ${ENET_DIR}/list.c
    ${ENET_DIR}/packet.c ${ENET_DIR}/peer.c ${ENET_DIR}/protocol.c ${ENET_DIR}/unix.c
    ${ENET_DIR}/win32.c)
  target_include_directories(chexa_enet SYSTEM PUBLIC ${ENET_DIR}/include)
  if(WIN32)
    target_link_libraries(chexa_enet PUBLIC ws2_32 winmm)
  else()
    # What ENet's own configure step finds on Linux.
    target_compile_definitions(chexa_enet PRIVATE HAS_FCNTL=1 HAS_POLL=1 HAS_GETADDRINFO=1
      HAS_GETNAMEINFO=1 HAS_INET_PTON=1 HAS_INET_NTOP=1 HAS_MSGHDR_FLAGS=1 HAS_SOCKLEN_T=1)
  endif()
  target_compile_options(chexa_enet PRIVATE -w)
endif()
