find_package(Python3 QUIET COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  add_test(NAME plot_ts_arguments
    COMMAND "${Python3_EXECUTABLE}" -m unittest discover -s test/reports -p test_plot_ts.py
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../..")
endif()
