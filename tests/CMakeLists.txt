find_package(Qt6 REQUIRED COMPONENTS Test)

# One executable per suite, so `ctest -j` runs them side by side.
function(cutora_test name)
  add_executable(${name} ${name}.cpp)
  target_link_libraries(${name} PRIVATE Qt6::Test ${ARGN})
  add_test(NAME ${name} COMMAND ${name} -o ${CMAKE_BINARY_DIR}/${name}.txt,txt)
endfunction()

cutora_test(tst_model cutora_model)
cutora_test(tst_edit cutora_model)

cutora_test(tst_media cutora_engine)
cutora_test(tst_render cutora_engine)
cutora_test(tst_audio cutora_engine)
cutora_test(tst_export cutora_engine)

set(FIXTURES ${CMAKE_BINARY_DIR}/fixtures)
foreach(t tst_media tst_render tst_audio tst_export)
  target_compile_definitions(${t} PRIVATE CUTORA_FIXTURES="${FIXTURES}" CUTORA_OUT="${CMAKE_BINARY_DIR}")
endforeach()
