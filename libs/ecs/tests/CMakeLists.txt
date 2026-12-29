set(component_name ecs)

include(Catch)

add_custom_target(${PROJECT_NAME}_${component_name}_build_all_tests)

# Test matrix: foreach C++ standard, foreach csl::mp in {standalone, with}
foreach(cxx_standard IN ITEMS 20 23)
	foreach(with_mp IN ITEMS 0 1)
		# KNOWN-LIMITATION: csl/mp.hpp uses static operator(), a C++23 feature rejected in C++20 by -Werror
		if (with_mp AND cxx_standard LESS 23)
			continue()
		endif()

		if (with_mp)
			set(variant "with_mp")
		else()
			set(variant "standalone")
		endif()
		set(test_name test_${PROJECT_NAME}_${component_name}_cxx${cxx_standard}_${variant})

		add_executable(${test_name} ${CMAKE_CURRENT_SOURCE_DIR}/test.cpp)
		set_target_properties(${test_name} PROPERTIES
			CXX_STANDARD ${cxx_standard}
		)
		target_compile_definitions(${test_name} PRIVATE CSL_ECS_TEST__WITH_MP=${with_mp})
		add_dependencies(${test_name} ${PROJECT_NAME}::${component_name})
		# csl::mp may be defined after this directory is processed: links are resolved at generation
		target_link_libraries(${test_name}
			PRIVATE
				${PROJECT_NAME}::${component_name}
				$<$<BOOL:${with_mp}>:${PROJECT_NAME}::mp>
				Catch2::Catch2WithMain
				csl_compile_warnings
		)

		catch_discover_tests(${test_name} TEST_SUFFIX " (C++${cxx_standard}, ${variant})")
		add_dependencies(${PROJECT_NAME}_${component_name}_build_all_tests ${test_name})
	endforeach()
endforeach()
