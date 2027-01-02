# yuri_add_views：把 .vue 单文件组件编译成 C++23 模块并接入目标。
#
# 用法：
#   yuri_add_views(<target>
#     MAIN
#     FILES app.vue
#   )
#
# 可选：
#   MAIN                将显式传入的 app.vue 生成的 main.cpp 作为目标入口
#   ROOT <dir>          组件模块名和输出相对路径的根目录，默认为当前源码目录
#   OUTPUT_DIRECTORY <dir>  生成源码目录，默认为项目根目录的 generated/cppm
#   METADATA <file>     Vue 控件、SDK 和样式元数据
#   YUC <yuc>           宿主机 yuc 可执行文件；未指定时使用缓存变量 YUC_EXECUTABLE 或 PATH
#   SHORTHAND           兼容旧版脚本的 void 函数声明写法

function(yuri_add_views target)
  set(options SHORTHAND MAIN)
  set(oneValueArgs OUTPUT_DIRECTORY ROOT METADATA YUC)
  set(multiValueArgs FILES)
  cmake_parse_arguments(ARG "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

  if(NOT ARG_ROOT)
    set(ARG_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
  endif()
  if(NOT ARG_OUTPUT_DIRECTORY)
    set(ARG_OUTPUT_DIRECTORY "${PROJECT_SOURCE_DIR}/generated/cppm")
  endif()
  if(NOT ARG_METADATA)
    get_filename_component(
      ARG_METADATA
      "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../metadata/yuri-ui.json"
      ABSOLUTE
    )
  endif()
  if(NOT ARG_FILES)
    message(FATAL_ERROR "yuri_add_views(${target}) 需要 FILES 参数")
  endif()

  get_filename_component(out_dir "${ARG_OUTPUT_DIRECTORY}" ABSOLUTE)
  get_filename_component(root_dir "${ARG_ROOT}" ABSOLUTE)
  get_filename_component(metadata_file "${ARG_METADATA}" ABSOLUTE)
  if(NOT EXISTS "${metadata_file}")
    message(FATAL_ERROR "找不到 yuri-ui 元数据：${metadata_file}")
  endif()
  file(MAKE_DIRECTORY "${out_dir}")

  # 按函数参数 YUC、缓存变量 YUC_EXECUTABLE、PATH 的顺序查找宿主机工具。
  if(ARG_YUC)
    set(yuc_command "${ARG_YUC}")
  elseif(YUC_EXECUTABLE)
    set(yuc_command "${YUC_EXECUTABLE}")
  else()
    find_program(YUC_EXECUTABLE NAMES yuc yuc.exe)
    if(NOT YUC_EXECUTABLE)
      message(FATAL_ERROR
        "yuri_add_views 需要宿主机 yuc 工具：请将 yuc 加入 PATH，"
        "或通过 -DYUC_EXECUTABLE=<path> 或函数参数 YUC 指定"
      )
    endif()
    set(yuc_command "${YUC_EXECUTABLE}")
  endif()
  if(NOT EXISTS "${yuc_command}")
    find_program(yuc_resolved NAMES "${yuc_command}")
    if(yuc_resolved)
      set(yuc_command "${yuc_resolved}")
    else()
      message(FATAL_ERROR "找不到 yuc 可执行文件：${yuc_command}")
    endif()
  endif()

  set(yuc_flags)
  if(ARG_SHORTHAND)
    list(APPEND yuc_flags --shorthand)
  endif()

  set(abs_files)
  foreach(rel IN LISTS ARG_FILES)
    get_filename_component(abs "${rel}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    list(APPEND abs_files "${abs}")
  endforeach()

  # 配置时生成源码，首次打开项目时 IDE 和模块扫描器就能读到完整文件集。
  set(state "${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/${target}.views")
  # depfile 追踪已知文件的改动，目录清单负责发现新增、删除或改名的模块。
  get_filename_component(framework "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.." ABSOLUTE)
  foreach(source_root IN ITEMS "${PROJECT_SOURCE_DIR}/src" "${framework}/src")
    file(GLOB_RECURSE native_files CONFIGURE_DEPENDS
      "${source_root}/*.cppm" "${source_root}/*.ixx" "${source_root}/*.mpp"
      "${source_root}/*.cpp" "${source_root}/*.cc" "${source_root}/*.cxx")
  endforeach()
  set(script "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/yuri-generate-views.cmake")
  set(arguments
    "-Dstate=${state}" "-Dtarget=${target}" "-Dout_dir=${out_dir}"
    "-Dapp_src=${PROJECT_SOURCE_DIR}/src" "-Dframework_src=${framework}/src"
    "-Dyuc=${yuc_command}" "-Droot_dir=${root_dir}" "-Dmetadata=${metadata_file}"
    "-Dflags=${yuc_flags}" -P "${script}" -- ${abs_files}
  )
  set(generate "${CMAKE_COMMAND}" ${arguments})
  execute_process(COMMAND ${generate}
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMAND_ERROR_IS_FATAL ANY
  )

  # Ninja 在检查 build.ninja 时先更新清单。清单内容不变时 restat 会跳过 CMake 重配置。
  set(plan "${state}/plan.json")
  file(READ "${plan}" manifest)
  string(JSON count LENGTH "${manifest}" modules)
  math(EXPR last "${count} - 1")
  set(all_outputs)
  foreach(i RANGE ${last})
    string(JSON output GET "${manifest}" modules ${i} output)
    file(TO_CMAKE_PATH "${output}" output)
    file(RELATIVE_PATH relative "${state}/stage" "${output}")
    list(APPEND all_outputs "${out_dir}/${relative}")
  endforeach()

  # 入口参与依赖追踪，但不能加入 CXX_MODULES 文件集。测试目标可以使用自己的 main。
  string(JSON main_file ERROR_VARIABLE no_main GET "${manifest}" main)
  set(main_output)
  if(NOT no_main)
    set(main_output "${out_dir}/main.cpp")
  elseif(ARG_MAIN)
    message(FATAL_ERROR "MAIN 需要在 FILES 中指定 app.vue，并使用支持生成 main.cpp 的 yuc")
  endif()
  if(ARG_MAIN)
    target_sources(${target} PRIVATE "${main_output}")
    set_property(TARGET ${target} PROPERTY YUC_GENERATED_MAIN "${main_output}")
  endif()

  set(type_files)
  # 同一个项目的多个视图目标共享 C++ 声明，Ninja 只允许一个规则拥有该输出。
  get_property(registered_types GLOBAL PROPERTY YUC_REGISTERED_TYPES)
  string(JSON type_count LENGTH "${manifest}" typeFiles)
  if(type_count GREATER 0)
    math(EXPR type_last "${type_count} - 1")
    foreach(i RANGE ${type_last})
      string(JSON path GET "${manifest}" typeFiles ${i})
      file(TO_CMAKE_PATH "${path}" path)
      if(NOT path IN_LIST registered_types)
        list(APPEND type_files "${path}")
      endif()
    endforeach()
    set_property(GLOBAL APPEND PROPERTY YUC_REGISTERED_TYPES ${type_files})
  endif()
  add_custom_command(
    OUTPUT "${plan}"
    BYPRODUCTS ${all_outputs} ${main_output} ${type_files}
    COMMAND ${generate}
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    DEPENDS "${script}" "${metadata_file}" "${yuc_command}"
    DEPFILE "${state}/plan.d"
    COMMENT "yuc 更新 ${target} 的视图源码"
    VERBATIM
  )
  add_custom_target(${target}_views DEPENDS "${plan}")
  add_dependencies(${target} ${target}_views)
  add_custom_target(${target}_watch
    COMMAND "${CMAKE_COMMAND}" -Dwatch=ON ${arguments}
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    USES_TERMINAL VERBATIM
  )
  add_custom_target(${target}_stop_watch
    COMMAND "${CMAKE_COMMAND}" -E touch "${state}/stop"
    VERBATIM
  )
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${plan}")

  # 生成源码单独成组，避免和应用默认模块集的 src/ 形成嵌套 BASE_DIRS。
  get_target_property(target_type ${target} TYPE)
  set(visibility PUBLIC)
  if(target_type STREQUAL "EXECUTABLE")
    # 应用视图可导入目标的私有原生模块，无需向其他目标发布。
    set(visibility PRIVATE)
  endif()
  target_sources(${target} ${visibility} FILE_SET yuri_generated_views TYPE CXX_MODULES
    BASE_DIRS "${out_dir}" FILES ${all_outputs}
  )
  set_property(TARGET ${target} PROPERTY CXX_SCAN_FOR_MODULES ON)
  set_property(TARGET ${target} APPEND PROPERTY YUC_GENERATED_VIEWS ${all_outputs})
endfunction()
