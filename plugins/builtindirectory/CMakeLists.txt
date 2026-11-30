include(BuildVeyonPlugin)

build_veyon_plugin(builtindirectory
	NAME BuiltinDirectory
	SOURCES
	BuiltinDirectoryPlugin.cpp
	BuiltinDirectoryConfigurationPage.cpp
	BuiltinDirectoryConfigurationPage.ui
	BuiltinDirectory.cpp
	ComputerDiscoveryDialog.cpp
	ComputerDiscoveryProbe.cpp
	BuiltinDirectoryPlugin.h
	BuiltinDirectoryConfiguration.h
	BuiltinDirectoryConfigurationPage.h
	BuiltinDirectory.h
	ComputerDiscoveryDialog.h
	ComputerDiscoveryProbe.h
	builtindirectory.qrc
	)
