# The fuzz targets, for libFuzzer and spp_tests' regression replay.
add_library(${PROJECT_NAME}_fuzz_targets)
spp_target_warnings(${PROJECT_NAME}_fuzz_targets)
target_sources(
  ${PROJECT_NAME}_fuzz_targets
  PUBLIC FILE_SET CXX_MODULES FILES targets.ixx
  PRIVATE targets.cpp)
target_compile_options(
  ${PROJECT_NAME}_fuzz_targets
  PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/std:c++latest>)
target_link_libraries(${PROJECT_NAME}_fuzz_targets PUBLIC ${PROJECT_NAME}_lib)

# One libFuzzer binary per target: spp_fuzz_<target>, listed in targets.txt.
if (SPP_FUZZ)
  set(_spp_fuzz_targets lexer parser)
  list(JOIN _spp_fuzz_targets "\n" _spp_fuzz_lines)
  file(GENERATE OUTPUT targets.txt CONTENT "${_spp_fuzz_lines}\n")
  foreach (target IN LISTS _spp_fuzz_targets)
    set(_spp_fuzz_target ${PROJECT_NAME}_fuzz_${target})
    add_executable(${_spp_fuzz_target} entry.cpp)
    spp_target_warnings(${_spp_fuzz_target})
    target_compile_definitions(
      ${_spp_fuzz_target} PRIVATE SPP_FUZZ_TARGET="${target}")
    target_link_libraries(
      ${_spp_fuzz_target} PRIVATE ${PROJECT_NAME}_fuzz_targets)
    target_link_options(${_spp_fuzz_target} PRIVATE -fsanitize=fuzzer)
  endforeach ()
endif ()
