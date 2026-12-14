# Compiler, archiver and linker set-up, applied to every target.

# /Zi routes debug info through one mspdbsrv, which sccache's
# parallel cl invocations cannot share; /Z7 puts it in the
# object files instead.
set(
  CMAKE_MSVC_DEBUG_INFORMATION_FORMAT
  "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>")

# /EHsc is explicit because CI's -DCMAKE_CXX_FLAGS replaces
# CMake's MSVC default flags, which is where it came from.
# clang-cl's preprocessor already conforms and ignores
# /Zc:preprocessor with a warning per file. /diagnostics:caret
# points at the column of each error, not just its line.
if (MSVC)
  add_compile_options(/EHsc)
  if (CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    add_compile_options(/Zc:preprocessor /diagnostics:caret)
  endif ()
  set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
else ()
  add_compile_options(-fvisibility-inlines-hidden)
endif ()

# The LTO-aware binutils wrappers only exist for GCC; clang
# and MSVC runners have no plain gcc-ar, and archiving fails
# if they are forced.
if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  set(CMAKE_AR gcc-ar)
  set(CMAKE_RANLIB gcc-ranlib)
  set(CMAKE_NM gcc-nm)
endif ()

# Local development builds against a custom GCC binary at
# "/usr/local/gcc-dev"; CI passes "-DSPP_USE_DEV_RPATH=OFF"
# so it doesn't bake in a path that isn't on the runner.
if (SPP_USE_DEV_RPATH)
  set(CMAKE_INSTALL_RPATH "/usr/local/gcc-dev/lib64;/usr/local/lib")
  set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE)
endif ()

# LLD everywhere, macOS included (ld64.lld): Apple's linker
# took ~7.5 min to link spp and spp_tests against the LLVM
# static libraries on a 3-core runner.
set(CMAKE_LINKER_TYPE LLD)
