include(BuildVeyonPlugin)

build_veyon_plugin(accessblock
	NAME AccessBlock
	SOURCES
	AccessBlockFeaturePlugin.cpp
	AccessBlockFeaturePlugin.h
	AccessBlockProtocol.cpp
	AccessBlockProtocol.h
	AccessBlockConfiguration.h
	AccessBlockApplyDialog.cpp
	AccessBlockApplyDialog.h
	AccessBlockGroupSettings.h
	AccessBlockCatalog.cpp
	AccessBlockCatalog.h
	AccessBlockCatalog.qrc
	AccessBlockGroupsDialog.cpp
	AccessBlockGroupsDialog.h
	UrlBlocker.cpp
	UrlBlocker.h
	ProcessBlocker.cpp
	ProcessBlocker.h)

if(WIN32)
	target_link_libraries(accessblock PRIVATE -ladvapi32 -lfwpuclnt -lktmw32 -lrpcrt4)
endif()

# Ship notices and the unmodified MPL-covered PSL source alongside binary distributions.
install(DIRECTORY ${CMAKE_SOURCE_DIR}/data/accessblock/
	DESTINATION ${VEYON_INSTALL_DATA_DIR}/accessblock)

if(WITH_TESTS)
	add_executable(AccessBlockCatalogTest
		AccessBlockCatalogTest.cpp
		AccessBlockCatalog.cpp
		AccessBlockCatalog.qrc
		AccessBlockGroupsDialog.cpp
		AccessBlockGroupsDialog.h)
	set_default_target_properties(AccessBlockCatalogTest)
	target_link_libraries(AccessBlockCatalogTest PRIVATE Qt${QT_MAJOR_VERSION}::Test Qt${QT_MAJOR_VERSION}::Widgets)
	add_test(NAME AccessBlockCatalogTest COMMAND AccessBlockCatalogTest)
	set_tests_properties(AccessBlockCatalogTest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
	find_package(Python3 COMPONENTS Interpreter QUIET)
	if(Python3_Interpreter_FOUND)
		add_test(NAME AccessBlockCatalogGeneratorTest
			COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/unit/test_accessblock_catalog.py)
	endif()

	add_executable(AccessBlockProtocolTest
		AccessBlockProtocolTest.cpp
		AccessBlockProtocol.cpp
		AccessBlockProtocol.h)
	set_default_target_properties(AccessBlockProtocolTest)
	target_link_libraries(AccessBlockProtocolTest PRIVATE
		veyon-core
		Qt${QT_MAJOR_VERSION}::Test)
	add_test(NAME AccessBlockProtocolTest COMMAND AccessBlockProtocolTest)

	add_executable(AccessBlockApplyDialogTest
		AccessBlockApplyDialogTest.cpp
		AccessBlockApplyDialog.cpp
		AccessBlockApplyDialog.h
		AccessBlockCatalog.cpp
		AccessBlockCatalog.h
		AccessBlockCatalog.qrc)
	set_default_target_properties(AccessBlockApplyDialogTest)
	target_link_libraries(AccessBlockApplyDialogTest PRIVATE
		veyon-core
		Qt${QT_MAJOR_VERSION}::Test
		Qt${QT_MAJOR_VERSION}::Widgets)
	add_test(NAME AccessBlockApplyDialogTest COMMAND AccessBlockApplyDialogTest)
	set_tests_properties(AccessBlockApplyDialogTest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
