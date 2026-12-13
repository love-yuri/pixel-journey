add_executable(render_bench)
target_sources(render_bench
  PRIVATE
  FILE_SET cxx_modules TYPE CXX_MODULES FILES
  render_bench.cppm
)
set_property(TARGET render_bench PROPERTY CXX_SCAN_FOR_MODULES ON)
target_link_libraries(render_bench PRIVATE yuri_lib)
