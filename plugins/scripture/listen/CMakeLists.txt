# laycue-listen: the small program behind "Listen for verses", with the speech recogniser it uses (Vosk, Apache 2.0)
# and its English voice files. Both are fetched once, from fixed addresses, and checked against fixed checksums.

add_executable(laycue-listen main.cpp)
target_link_libraries(laycue-listen PRIVATE ${CMAKE_DL_LIBS})
# No separate Visual C++ runtime needed on the user's computer.
set_target_properties(laycue-listen PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded")

set(_files "https://files.pythonhosted.org/packages")
if(OS_WINDOWS)
  set(
    _url
    "${_files}/c0/4c/deb0861f7da9696f8a255f1731bb73e9412cca29c4b3888a3fcb2a930a59/vosk-0.3.45-py3-none-win_amd64.whl"
  )
  set(_hash 6994ddc68556c7e5730c3b6f6bad13320e3519b13ce3ed2aa25a86724e7c10ac)
  set(_library libvosk.dll libgcc_s_seh-1.dll libstdc++-6.dll libwinpthread-1.dll)
elseif(OS_MACOS)
  set(
    _url
    "${_files}/44/19/5e8299237bc2005c3d155d3b48adba6fd6484465ad5c970302fc1d37947d/vosk-0.3.44-py3-none-macosx_10_6_universal2.whl"
  )
  set(_hash 029d0b3d6a5cff874c575b8a5814a4cccfb37608cff52e846c02a8c67a882801)
  set(_library libvosk.dyld)
else()
  set(
    _url
    "${_files}/fc/ca/83398cfcd557360a3d7b2d732aee1c5f6999f68618d1645f38d53e14c9ff/vosk-0.3.45-py3-none-manylinux_2_12_x86_64.manylinux2010_x86_64.whl"
  )
  set(_hash 25e025093c4399d7278f543568ed8cc5460ac3a4bf48c23673ace1e25d26619f)
  set(_library libvosk.so)
endif()
set(_voice_url "https://repo1.maven.org/maven2/com/alphacephei/vosk-model-en/0.3.45/vosk-model-en-0.3.45.aar")
set(_voice_hash 8a5792fccaf873b4745dbd1b3fe19d8a77a15898e806674020eea820424771cd)

function(laycue_fetch url hash file)
  file(DOWNLOAD "${url}" "${file}" EXPECTED_HASH SHA256=${hash} TLS_VERIFY ON STATUS _status)
  list(GET _status 0 _code)
  if(NOT _code EQUAL 0)
    message(FATAL_ERROR "Could not download ${url}: ${_status}")
  endif()
endfunction()

set(_cache "${CMAKE_SOURCE_DIR}/.deps/listen")
set(_stage "${CMAKE_CURRENT_BINARY_DIR}/files")
set(LAYCUE_LISTEN_FILES "${_stage}" PARENT_SCOPE)
set(_done "${_stage}.done")
set(_wanted "${_hash} ${_voice_hash}")
set(_have "")
if(EXISTS "${_done}")
  file(READ "${_done}" _have)
endif()
if(NOT _have STREQUAL _wanted)
  message(STATUS "Fetching the speech recogniser for laycue-listen")
  laycue_fetch("${_url}" ${_hash} "${_cache}/vosk.zip")
  laycue_fetch("${_voice_url}" ${_voice_hash} "${_cache}/voice.zip")
  set(_unpacked "${CMAKE_CURRENT_BINARY_DIR}/unpacked")
  file(REMOVE_RECURSE "${_unpacked}" "${_stage}")
  file(ARCHIVE_EXTRACT INPUT "${_cache}/vosk.zip" DESTINATION "${_unpacked}")
  file(ARCHIVE_EXTRACT INPUT "${_cache}/voice.zip" DESTINATION "${_unpacked}")
  file(MAKE_DIRECTORY "${_stage}")
  foreach(_name IN LISTS _library)
    file(COPY "${_unpacked}/vosk/${_name}" DESTINATION "${_stage}")
  endforeach()
  if(OS_MACOS)
    file(RENAME "${_stage}/libvosk.dyld" "${_stage}/libvosk.dylib")
  endif()
  file(RENAME "${_unpacked}/assets/model-en-us" "${_stage}/model")
  file(REMOVE_RECURSE "${_unpacked}")
  file(WRITE "${_done}" "${_wanted}")
endif()
