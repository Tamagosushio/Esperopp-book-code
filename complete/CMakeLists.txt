cmake_minimum_required(VERSION 3.20)
project(epp VERSION 0.0.0 LANGUAGES CXX)

add_library(epp_compiler STATIC
  src/unicode/x_system.cc
  src/source/utf8.cc
  src/lexer/token.cc
  src/lexer/lexer.cc
  src/lexer/fixed_token.cc
)
target_compile_features(epp_compiler PUBLIC cxx_std_20)
target_include_directories(epp_compiler
  PUBLIC "${PROJECT_SOURCE_DIR}/include"
)

add_executable(epp src/driver/cli_main.cc)
target_include_directories(epp PRIVATE
  "${PROJECT_SOURCE_DIR}/include"
)
target_link_libraries(epp PRIVATE epp_compiler)

target_sources(epp_compiler PRIVATE
  src/ast/node.cc
  src/parser/parser.cc
)

target_sources(epp_compiler PRIVATE
  src/morphology/identifier.cc
  src/sema/declaration.cc
  src/sema/expression.cc
  src/sema/flow.cc
  src/sema/function.cc
  src/sema/function_table.cc
  src/sema/integer_literal.cc
  src/sema/name_resolution.cc
  src/sema/program.cc
  src/sema/scope.cc
  src/sema/statement.cc
  src/sema/type.cc
)

target_sources(epp_compiler PRIVATE
  src/source/source_file.cc
  src/source/source_position.cc
  src/frontend/analyze.cc
  src/ir/lower.cc
)

enable_language(C)
find_package(LLVM 17 REQUIRED CONFIG)
separate_arguments(
  EPP_LLVM_DEFINITIONS NATIVE_COMMAND "${LLVM_DEFINITIONS}"
)
target_sources(epp_compiler PRIVATE
  src/codegen/llvm_ir.cc
  src/codegen/llvm_module.cc
  src/codegen/object.cc
)
target_include_directories(epp_compiler SYSTEM PRIVATE
  ${LLVM_INCLUDE_DIRS}
)
target_compile_options(epp_compiler PRIVATE ${EPP_LLVM_DEFINITIONS})
if(LLVM_LINK_LLVM_DYLIB AND TARGET LLVM)
  target_link_libraries(epp_compiler PRIVATE LLVM)
else()
  llvm_map_components_to_libnames(EPP_LLVM_LIBS Core Support native)
  target_link_libraries(epp_compiler PRIVATE ${EPP_LLVM_LIBS})
endif()


set(EPP_ENABLE_LLVM ON)
set(EPP_NATIVE_BUILD_ENABLED ON)
set(EPP_VERSION_SUFFIX dev)
configure_file(
  cmake/version_config.h.in generated/epp/version_config.h @ONLY
)
configure_file(
  cmake/driver_config.h.in generated/epp/driver_config.h @ONLY
)
target_sources(epp_compiler PRIVATE
  src/diagnostics/diagnostic.cc
  src/diagnostics/ir_lower.cc
  src/diagnostics/lexer.cc
  src/diagnostics/parser.cc
  src/diagnostics/sema.cc
  src/diagnostics/source_analysis.cc
  src/driver/build_arguments.cc
  src/driver/build_executable.cc
  src/version.cc
)
target_include_directories(epp_compiler PRIVATE
  "${PROJECT_BINARY_DIR}/generated"
)
target_include_directories(epp PRIVATE
  "${PROJECT_BINARY_DIR}/generated"
)
add_library(epp_runtime STATIC
  src/runtime/output.cc
  src/runtime/input.cc
  src/runtime/string.cc
  src/runtime/integer.cc
  src/runtime/tape.cc
  src/source/utf8.cc
)
target_compile_features(epp_runtime PRIVATE cxx_std_20)
target_include_directories(epp_runtime PRIVATE
  "${PROJECT_SOURCE_DIR}/include"
)
add_dependencies(epp epp_runtime)
target_compile_definitions(epp PRIVATE
  EPP_OUTPUT_RUNTIME="$<TARGET_FILE:epp_runtime>"
)
