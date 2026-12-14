add_executable(mouse_dispatch_test)
target_sources(mouse_dispatch_test
  PRIVATE
  FILE_SET cxx_modules TYPE CXX_MODULES FILES
  mouse_dispatch_test.cppm
)
set_property(TARGET mouse_dispatch_test PROPERTY CXX_SCAN_FOR_MODULES ON)
target_link_libraries(mouse_dispatch_test PRIVATE yuri_lib)
add_test(NAME mouse_dispatch_test COMMAND mouse_dispatch_test)

add_executable(graphics_test)
target_sources(graphics_test
  PRIVATE
  FILE_SET cxx_modules TYPE CXX_MODULES FILES
  graphics_test.cppm
)
set_property(TARGET graphics_test PROPERTY CXX_SCAN_FOR_MODULES ON)
target_link_libraries(graphics_test PRIVATE yuri_lib)
add_test(NAME graphics_test COMMAND graphics_test)
