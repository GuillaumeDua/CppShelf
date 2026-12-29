set(component_name ecs)

include(Catch)

add_custom_target(${PROJECT_NAME}_${component_name}_build_all_tests)

foreach(cxx_standard IN ITEMS 20 23)
	set(test_name test_${PROJECT_NAME}_${component_name}_cxx${cxx_standard})

	add_executable(${test_name} ${CMAKE_CURRENT_SOURCE_DIR}/test.cpp)
	set_target_properties(${test_name} PROPERTIES
		CXX_STANDARD ${cxx_standard}
	)
	add_dependencies(${test_name} ${PROJECT_NAME}::${component_name})
	target_link_libraries(${test_name}
		PRIVATE
			${PROJECT_NAME}::${component_name}
			Catch2::Catch2WithMain
			csl_compile_warnings
	)

	catch_discover_tests(${test_name} TEST_SUFFIX " (C++${cxx_standard})")
	add_dependencies(${PROJECT_NAME}_${component_name}_build_all_tests ${test_name})
endforeach()
