# laycue-listen: the small program behind "Listen for verses", with the two speech recognisers it uses and their English
# voice files: Vosk (Apache 2.0) for the names of references, and TinyASR (Apache 2.0) for dictation. All are fetched once, from fixed addresses, and checked against fixed checksums.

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
# TinyASR has no ready-made libraries, so it is built here, with Rust. It uses no other Rust packages. tinyasr.sha256
# lists the files that are needed: its other 37 voice files are not fetched.
set(_tiny_commit c2e03f26442ab2e4b9e14c3919a85eede2f86d84)
set(_tiny_url "https://raw.githubusercontent.com/dkaraush/tinyasr/${_tiny_commit}")
set(_tiny_list "${CMAKE_CURRENT_SOURCE_DIR}/tinyasr.sha256")
file(SHA256 "${_tiny_list}" _tiny_hash)

function(laycue_fetch url hash file)
  file(DOWNLOAD "${url}" "${file}" EXPECTED_HASH SHA256=${hash} TLS_VERIFY ON STATUS _status)
  list(GET _status 0 _code)
  if(NOT _code EQUAL 0)
    message(FATAL_ERROR "Could not download ${url}: ${_status}")
  endif()
endfunction()

function(laycue_run)
  execute_process(COMMAND ${ARGV} RESULT_VARIABLE _code OUTPUT_VARIABLE _said ERROR_VARIABLE _said)
  if(NOT _code EQUAL 0)
    message(FATAL_ERROR "${ARGV} failed (${_code}): ${_said}")
  endif()
endfunction()

function(laycue_gunzip from to)
  if(OS_WINDOWS)
    # Windows has no gzip of its own, but PowerShell can.
    set(_script "${CMAKE_CURRENT_BINARY_DIR}/gunzip.ps1")
    file(
      WRITE "${_script}"
      [=[
param($from, $to)
$ErrorActionPreference = 'Stop'
$in = [IO.File]::OpenRead($from)
$out = [IO.File]::Create($to)
$gzip = New-Object IO.Compression.GZipStream($in, [IO.Compression.CompressionMode]::Decompress)
$gzip.CopyTo($out)
$out.Close()
$gzip.Close()
]=]
    )
    laycue_run(powershell -NoProfile -ExecutionPolicy Bypass -File "${_script}" "${from}" "${to}")
  else()
    execute_process(COMMAND gzip -dc "${from}" OUTPUT_FILE "${to}" RESULT_VARIABLE _code)
    if(NOT _code EQUAL 0)
      message(FATAL_ERROR "Could not unpack ${from}")
    endif()
  endif()
endfunction()

function(laycue_build_tinyasr folder library)
  find_program(LAYCUE_CARGO cargo HINTS "$ENV{CARGO_HOME}/bin" "$ENV{HOME}/.cargo/bin" "$ENV{USERPROFILE}/.cargo/bin")
  if(NOT LAYCUE_CARGO)
    message(FATAL_ERROR "Laycue needs Rust to build TinyASR for \"Listen for verses\": https://rustup.rs")
  endif()
  message(STATUS "Building TinyASR for laycue-listen")
  set(_flags "")
  if(OS_WINDOWS)
    set(_targets x86_64-pc-windows-msvc)
    set(_flags "-Ctarget-feature=+crt-static") # like laycue-listen itself
  elseif(OS_MACOS)
    set(_targets aarch64-apple-darwin x86_64-apple-darwin)
    laycue_run(rustup target add ${_targets})
  else()
    set(_targets ${CMAKE_SYSTEM_PROCESSOR}-unknown-linux-gnu)
  endif()
  get_filename_component(_name "${library}" NAME)
  set(_built "")
  foreach(_target IN LISTS _targets)
    laycue_run(
      "${CMAKE_COMMAND}" -E env "RUSTFLAGS=${_flags}" "MACOSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}"
      "${LAYCUE_CARGO}" build --release --offline --features c-api --target ${_target}
      --manifest-path "${folder}/Cargo.toml" --target-dir "${folder}/target"
    )
    list(APPEND _built "${folder}/target/${_target}/release/${_name}")
  endforeach()
  if(OS_MACOS)
    laycue_run(lipo -create ${_built} -output "${library}")
  else()
    file(COPY ${_built} DESTINATION "${folder}")
  endif()
  file(REMOVE_RECURSE "${folder}/target")
endfunction()

set(_cache "${CMAKE_SOURCE_DIR}/.deps/listen")
set(_stage "${CMAKE_CURRENT_BINARY_DIR}/files")
set(LAYCUE_LISTEN_FILES "${_stage}" PARENT_SCOPE)
set(_done "${_stage}.done")
set(_tiny "${CMAKE_CURRENT_BINARY_DIR}/tinyasr")
set(_tiny_library "${_tiny}/${CMAKE_STATIC_LIBRARY_PREFIX}tinyasr${CMAKE_STATIC_LIBRARY_SUFFIX}")
set(_wanted "${_hash} ${_voice_hash} ${_tiny_commit} ${_tiny_hash}")
set(_have "")
if(EXISTS "${_done}")
  file(READ "${_done}" _have)
endif()
if(NOT _have STREQUAL _wanted)
  message(STATUS "Fetching the speech recognisers for laycue-listen")
  laycue_fetch("${_url}" ${_hash} "${_cache}/vosk.zip")
  laycue_fetch("${_voice_url}" ${_voice_hash} "${_cache}/voice.zip")
  file(STRINGS "${_tiny_list}" _tiny_files)
  foreach(_line IN LISTS _tiny_files)
    string(REPLACE " " ";" _line "${_line}")
    list(GET _line 0 _file_hash)
    list(GET _line 1 _file)
    laycue_fetch("${_tiny_url}/${_file}" ${_file_hash} "${_cache}/tinyasr/${_file}")
  endforeach()
  set(_unpacked "${CMAKE_CURRENT_BINARY_DIR}/unpacked")
  file(REMOVE_RECURSE "${_unpacked}" "${_stage}" "${_tiny}")
  file(ARCHIVE_EXTRACT INPUT "${_cache}/vosk.zip" DESTINATION "${_unpacked}")
  file(ARCHIVE_EXTRACT INPUT "${_cache}/voice.zip" DESTINATION "${_unpacked}")
  file(MAKE_DIRECTORY "${_stage}/words")
  foreach(_name IN LISTS _library)
    file(COPY "${_unpacked}/vosk/${_name}" DESTINATION "${_stage}")
  endforeach()
  if(OS_MACOS)
    file(RENAME "${_stage}/libvosk.dyld" "${_stage}/libvosk.dylib")
  endif()
  file(RENAME "${_unpacked}/assets/model-en-us" "${_stage}/model")
  laycue_gunzip("${_cache}/tinyasr/models/en-ru-uk.tzf.gz" "${_stage}/words/english.tzf")
  laycue_gunzip("${_cache}/tinyasr/models/silero_vad.onnx.gz" "${_stage}/words/silero_vad.onnx")
  file(COPY "${_cache}/tinyasr/" DESTINATION "${_tiny}" PATTERN "models" EXCLUDE)
  laycue_build_tinyasr("${_tiny}" "${_tiny_library}")
  file(REMOVE_RECURSE "${_unpacked}")
  file(WRITE "${_done}" "${_wanted}")
endif()
target_include_directories(laycue-listen SYSTEM PRIVATE "${_tiny}/include")
target_link_libraries(laycue-listen PRIVATE "${_tiny_library}")
if(OS_WINDOWS)
  target_link_libraries(
    laycue-listen
    PRIVATE ntdll userenv ws2_32 dbghelp bcrypt synchronization
  )
elseif(NOT OS_MACOS)
  target_link_libraries(laycue-listen PRIVATE m)
endif()
