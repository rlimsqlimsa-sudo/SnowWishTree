// Copyright 2024 PICO Inc. All Rights Reserved.

#pragma once

#include "ToolsetRegistry/ToolsetDefinition.h"

#include "PICOOpenXRDiagnosticToolset.generated.h"

/**
 * Read-only diagnostic tools for the PICO OpenXR plugin.
 */
UCLASS(MinimalAPI)
class UPICOOpenXRDiagnosticToolset : public UToolsetDefinition
{
	GENERATED_BODY()

public:
	virtual FString GetToolsetVersion() const override
	{
		return TEXT("0.1");
	}

	/**
	 * Returns a developer-facing capability index for PICO OpenXR MCP.
	 * @return JSON object with common requests, toolsets, tools, write-operation policy, and recommended starting points.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|Diagnostics")
	static FString GetPICOMCPCapabilities();

	/**
	 * Returns PICO OpenXR plugin metadata and whether related editor MCP dependencies are enabled.
	 * @return JSON object with plugin status, paths, version, and dependency state.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|Diagnostics")
	static FString GetPluginStatus();

	/**
	 * Returns a developer-oriented project health report for PICO OpenXR setup.
	 * @return JSON object with summary, checks, and recommended next actions.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|Diagnostics")
	static FString GetProjectHealthCheck();

	/**
	 * Returns a read-only fix plan for warning and error checks reported by GetProjectHealthCheck.
	 * @return JSON object with classified actions, auto-fix eligibility, config targets, and manual next steps.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|Diagnostics")
	static FString GetProjectHealthFixPlan();

	/**
	 * Returns load state for the PICO OpenXR modules compiled into this plugin.
	 * @return JSON object keyed by module name, with existence and load state.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|Diagnostics")
	static FString GetModuleStatus();

	/**
	 * Returns values for PICO/OpenXR-related console variables that commonly affect diagnostics.
	 * @return JSON object keyed by CVar name. Missing CVars are included with exists=false.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|Diagnostics")
	static FString GetCVarSnapshot();

	/**
	 * Returns the configured and live state for PICO Android FB foveation.
	 * @return JSON object with generator selection, startup level, Android Device Profile, and runtime CVars.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|Diagnostics")
	static FString GetFBFoveationSnapshot();

	/**
	 * Returns selected Android packaging and signing settings relevant to PICO OpenXR builds.
	 * @return JSON object with ProjectPackagingSettings and AndroidRuntimeSettings values.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|Diagnostics")
	static FString GetAndroidConfigSnapshot();
};
