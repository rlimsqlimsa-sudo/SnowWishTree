// Copyright 2024 PICO Inc. All Rights Reserved.

#include "Modules/ModuleManager.h"
#include "ToolsetRegistry/UToolsetRegistry.h"

#include "PICOAndroidDeviceToolset.h"
#include "PICOEditorLifecycleToolset.h"
#include "PICOUnrealBuildToolset.h"
#include "PICOOpenXRAndroidToolchainToolset.h"
#include "PICOOpenXRControllerInputToolset.h"
#include "PICOOpenXRDiagnosticToolset.h"
#include "PICOOpenXRProjectConfigToolset.h"

class FPICOUnrealMCPModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		UToolsetRegistry::RegisterToolsetClass(UPICOAndroidDeviceToolset::StaticClass());
		UToolsetRegistry::RegisterToolsetClass(UPICOEditorLifecycleToolset::StaticClass());
		UToolsetRegistry::RegisterToolsetClass(UPICOUnrealBuildToolset::StaticClass());
		UToolsetRegistry::RegisterToolsetClass(UPICOOpenXRAndroidToolchainToolset::StaticClass());
		UToolsetRegistry::RegisterToolsetClass(UPICOOpenXRControllerInputToolset::StaticClass());
		UToolsetRegistry::RegisterToolsetClass(UPICOOpenXRDiagnosticToolset::StaticClass());
		UToolsetRegistry::RegisterToolsetClass(UPICOOpenXRProjectConfigToolset::StaticClass());
	}

	virtual void ShutdownModule() override
	{
		UPICOUnrealBuildToolset::ShutdownBuildAutomation();
		UToolsetRegistry::UnregisterToolsetClass(UPICOOpenXRProjectConfigToolset::StaticClass());
		UToolsetRegistry::UnregisterToolsetClass(UPICOOpenXRDiagnosticToolset::StaticClass());
		UToolsetRegistry::UnregisterToolsetClass(UPICOOpenXRControllerInputToolset::StaticClass());
		UToolsetRegistry::UnregisterToolsetClass(UPICOOpenXRAndroidToolchainToolset::StaticClass());
		UToolsetRegistry::UnregisterToolsetClass(UPICOUnrealBuildToolset::StaticClass());
		UToolsetRegistry::UnregisterToolsetClass(UPICOEditorLifecycleToolset::StaticClass());
		UToolsetRegistry::UnregisterToolsetClass(UPICOAndroidDeviceToolset::StaticClass());
	}
};

IMPLEMENT_MODULE(FPICOUnrealMCPModule, PICOUnrealMCP)
