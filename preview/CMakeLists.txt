add_executable(yuri-ui-preview)
target_sources(yuri-ui-preview
  PRIVATE
  FILE_SET CXX_MODULES TYPE CXX_MODULES FILES
  json.cppm
  ipc.cppm
  preview.cppm
)
set_property(TARGET yuri-ui-preview PROPERTY CXX_SCAN_FOR_MODULES ON)
target_link_libraries(yuri-ui-preview PRIVATE yuri_lib)
if(WIN32)
  target_link_libraries(yuri-ui-preview PRIVATE ws2_32.lib)
endif()
get_filename_component(_yuri_metadata "${CMAKE_CURRENT_LIST_DIR}/../metadata/yuri-ui.json" ABSOLUTE)
target_compile_definitions(yuri-ui-preview PRIVATE
  YURI_METADATA_PATH="${_yuri_metadata}"
)
