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
if(WIN32)
  target_link_libraries(tst_audio PRIVATE ole32)
endif()
cutora_test(tst_analysis cutora_engine)
cutora_test(tst_export cutora_engine)
cutora_test(tst_player cutora_engine)
cutora_test(tst_updates cutora_app)
cutora_test(tst_app cutora_app cutora_appplugin)
cutora_test(tst_project cutora_app cutora_appplugin)
cutora_test(tst_screens cutora_app cutora_appplugin)

set(FIXTURES ${CMAKE_BINARY_DIR}/fixtures)
foreach(t tst_media tst_render tst_audio tst_analysis tst_export tst_player tst_app tst_project tst_screens)
  target_compile_definitions(${t} PRIVATE CUTORA_FIXTURES="${FIXTURES}" CUTORA_OUT="${CMAKE_BINARY_DIR}")
endforeach()
set_tests_properties(tst_player tst_app tst_project tst_screens PROPERTIES ENVIRONMENT "CUTORA_AUDIO=null")
set_tests_properties(tst_player PROPERTIES RUN_SERIAL TRUE) # measures real time

if(WIN32)
  add_executable(perf perf.cpp)
  target_link_libraries(perf PRIVATE Qt6::Test cutora_app cutora_appplugin psapi)
  target_compile_definitions(perf PRIVATE CUTORA_FIXTURES="${FIXTURES}" CUTORA_OUT="${CMAKE_BINARY_DIR}")
endif()
