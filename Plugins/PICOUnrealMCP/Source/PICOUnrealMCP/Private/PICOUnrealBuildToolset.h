// Copyright 2024 PICO Inc. All Rights Reserved.

#pragma once

#include "ToolsetRegistry/ToolsetDefinition.h"

#include "PICOUnrealBuildToolset.generated.h"

/**
 * Android APK packaging automation tools for PICO Unreal MCP workflows.
 */
UCLASS(MinimalAPI)
class UPICOUnrealBuildToolset : public UToolsetDefinition
{
	GENERATED_BODY()

public:
	virtual FString GetToolsetVersion() const override
	{
		return TEXT("0.1");
	}

	/**
	 * Returns the resolved command plan for Android ASTC APK packaging.
	 * @param Operation Supported value: PackageAndroidApk.
	 * @param PluginPath Reserved for future use. Ignored by this operation.
	 * @return JSON object with resolved paths, command arguments, expected artifacts, warnings, and approval guidance.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|Build")
	static FString GetUnrealBuildAutomationPlan(const FString& Operation, const FString& PluginPath);

	/**
	 * Runs or previews Android ASTC APK packaging.
	 * @param Operation Supported value: PackageAndroidApk.
	 * @param PluginPath Reserved for future use. Ignored by this operation.
	 * @param bDryRun If true, reports the command plan without executing it.
	 * @return JSON object with command plan, process result, exit code, output tail, and expected artifacts.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|Build")
	static FString RunUnrealBuildAutomation(const FString& Operation, const FString& PluginPath, bool bDryRun);

	/** Returns status and accumulated output for the current or most recent build automation process. */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|Build")
	static FString GetUnrealBuildAutomationStatus();

	/** Cancels the active build automation process and its child process tree. */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|Build")
	static FString CancelUnrealBuildAutomation();

	/** Terminates and releases any managed UAT process during module shutdown. */
	static void ShutdownBuildAutomation();
};
