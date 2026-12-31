# laycue-listen: the small program behind "Listen for verses", with the two speech recognisers it uses and their English
# voice files: Vosk (Apache 2.0) for the names of references, and sherpa-onnx (Apache 2.0) with Kroko's voice files
# (CC BY-SA) for dictation. All are fetched once, from fixed addresses, and checked against fixed checksums.

add_executable(laycue-listen main.cpp)
find_package(Threads REQUIRED)
target_link_libraries(laycue-listen PRIVATE ${CMAKE_DL_LIBS} Threads::Threads)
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
  set(
    _words_url
    "${_files}/17/1c/c257f40d17c228c627961f7d65fbb2aa4397c7393cb6779b99eeb32f9947/sherpa_onnx_core-2.0.4-py3-none-win_amd64.whl"
  )
  set(_words_hash c4ae7a06bedc35b52f1278c2dbddd5d33758ae0573a11357bcf87577c8502574)
  set(_words_library sherpa-onnx-c-api.dll onnxruntime.dll)
elseif(OS_MACOS)
  set(
    _url
    "${_files}/44/19/5e8299237bc2005c3d155d3b48adba6fd6484465ad5c970302fc1d37947d/vosk-0.3.44-py3-none-macosx_10_6_universal2.whl"
  )
  set(_hash 029d0b3d6a5cff874c575b8a5814a4cccfb37608cff52e846c02a8c67a882801)
  set(_library libvosk.dyld)
  set(
    _words_url
    "${_files}/89/fc/47f889c878dd6158ecef7b671b0eb33dc58c5e66fe6a1a482200ea8ed770/sherpa_onnx_core-2.0.4-py3-none-macosx_10_15_universal2.whl"
  )
  set(_words_hash c2bbef7dd49e07cdab01de489a6e983c83bf49b70078474c65107f2b27361625)
  set(_words_library libsherpa-onnx-c-api.dylib libonnxruntime.dylib)
else()
  set(
    _url
    "${_files}/fc/ca/83398cfcd557360a3d7b2d732aee1c5f6999f68618d1645f38d53e14c9ff/vosk-0.3.45-py3-none-manylinux_2_12_x86_64.manylinux2010_x86_64.whl"
  )
  set(_hash 25e025093c4399d7278f543568ed8cc5460ac3a4bf48c23673ace1e25d26619f)
  set(_library libvosk.so)
  set(
    _words_url
    "${_files}/eb/49/72fc824414b42d3f0729f9b6ed7f43c1c506b085b0f927f6217ebcbe6c02/sherpa_onnx_core-2.0.4-py3-none-manylinux2014_x86_64.whl"
  )
  set(_words_hash 085a997fd0d12f1b0dcc98c72dfeed8127be31d88399fb28122c524cb4585698)
  set(_words_library libsherpa-onnx-c-api.so libonnxruntime.so)
endif()
set(_voice_url "https://repo1.maven.org/maven2/com/alphacephei/vosk-model-en/0.3.45/vosk-model-en-0.3.45.aar")
set(_voice_hash 8a5792fccaf873b4745dbd1b3fe19d8a77a15898e806674020eea820424771cd)
set(_kroko "sherpa-onnx-streaming-zipformer-en-kroko-2025-08-06")
set(_kroko_url "https://github.com/k2-fsa/sherpa-onnx/releases/download/asr-models/${_kroko}.tar.bz2")
set(_kroko_hash c8676e5ff9ac2a85296e53ee0fd4d5fb1db6770e7a7647166eeafe349ade6834)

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
set(_include "${CMAKE_CURRENT_BINARY_DIR}/include")
set(_wanted "${_hash} ${_voice_hash} ${_words_hash} ${_kroko_hash}")
set(_have "")
if(EXISTS "${_done}")
  file(READ "${_done}" _have)
endif()
if(NOT _have STREQUAL _wanted)
  message(STATUS "Fetching the speech recognisers for laycue-listen")
  laycue_fetch("${_url}" ${_hash} "${_cache}/vosk.zip")
  laycue_fetch("${_voice_url}" ${_voice_hash} "${_cache}/voice.zip")
  laycue_fetch("${_words_url}" ${_words_hash} "${_cache}/words.zip")
  laycue_fetch("${_kroko_url}" ${_kroko_hash} "${_cache}/kroko.tar.bz2")
  set(_unpacked "${CMAKE_CURRENT_BINARY_DIR}/unpacked")
  file(REMOVE_RECURSE "${_unpacked}" "${_stage}" "${_include}")
  file(ARCHIVE_EXTRACT INPUT "${_cache}/vosk.zip" DESTINATION "${_unpacked}")
  file(ARCHIVE_EXTRACT INPUT "${_cache}/voice.zip" DESTINATION "${_unpacked}")
  file(ARCHIVE_EXTRACT INPUT "${_cache}/words.zip" DESTINATION "${_unpacked}")
  file(ARCHIVE_EXTRACT INPUT "${_cache}/kroko.tar.bz2" DESTINATION "${_unpacked}")
  file(MAKE_DIRECTORY "${_stage}/words")
  foreach(_name IN LISTS _library)
    file(COPY "${_unpacked}/vosk/${_name}" DESTINATION "${_stage}")
  endforeach()
  if(OS_MACOS)
    file(RENAME "${_stage}/libvosk.dyld" "${_stage}/libvosk.dylib")
  endif()
  file(RENAME "${_unpacked}/assets/model-en-us" "${_stage}/model")
  foreach(_name IN LISTS _words_library)
    file(COPY "${_unpacked}/sherpa_onnx/lib/${_name}" DESTINATION "${_stage}/words")
  endforeach()
  foreach(_name IN ITEMS encoder.onnx decoder.onnx joiner.onnx tokens.txt)
    file(COPY "${_unpacked}/${_kroko}/${_name}" DESTINATION "${_stage}/words")
  endforeach()
  file(COPY "${_unpacked}/sherpa_onnx/include/" DESTINATION "${_include}")
  file(REMOVE_RECURSE "${_unpacked}")
  file(WRITE "${_done}" "${_wanted}")
endif()
target_include_directories(laycue-listen SYSTEM PRIVATE "${_include}")
