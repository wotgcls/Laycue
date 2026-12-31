laycue_add_plugin(
  laycue-scripture
  SOURCES
    src/plugin-main.cpp
    src/core/bible.cpp
    src/core/bible.hpp
    src/core/books.cpp
    src/core/books.hpp
    src/core/dictation.cpp
    src/core/dictation.hpp
    src/core/reference.cpp
    src/core/reference.hpp
    src/core/spoken.cpp
    src/core/spoken.hpp
    src/core/templates.cpp
    src/core/templates.hpp
    src/obs/verse-listener.cpp
    src/obs/verse-listener.hpp
    src/store/scripture-io.cpp
    src/store/scripture-io.hpp
    src/ui/listen-card.cpp
    src/ui/listen-card.hpp
    src/ui/reference-box.cpp
    src/ui/reference-box.hpp
    src/ui/scripture-dock.cpp
    src/ui/scripture-dock.hpp
)

# "Listen for verses": its program, the speech recogniser and the voice files go into data/listen beside the licences.
add_subdirectory(listen)
add_dependencies(laycue-scripture laycue-listen)
if(OS_MACOS)
  add_custom_command(
    TARGET laycue-scripture
    POST_BUILD
    COMMAND
      "${CMAKE_COMMAND}" -E copy_directory "${LAYCUE_LISTEN_FILES}"
      "$<TARGET_BUNDLE_CONTENT_DIR:laycue-scripture>/Resources/listen"
    COMMAND
      "${CMAKE_COMMAND}" -E copy "$<TARGET_FILE:laycue-listen>"
      "$<TARGET_BUNDLE_CONTENT_DIR:laycue-scripture>/Resources/listen/laycue-listen"
    COMMENT "Add the listening program to the plugin"
    VERBATIM
  )
else()
  if(OS_WINDOWS)
    set(_listen "laycue-scripture/data/listen")
  else()
    set(_listen "${CMAKE_INSTALL_DATAROOTDIR}/obs/obs-plugins/laycue-scripture/listen")
  endif()
  install(TARGETS laycue-listen RUNTIME DESTINATION "${_listen}")
  install(DIRECTORY "${LAYCUE_LISTEN_FILES}/" DESTINATION "${_listen}")
endif()
