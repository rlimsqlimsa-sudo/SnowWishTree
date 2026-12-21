// Copyright 2024 PICO Inc. All Rights Reserved.

#pragma once

#include "ToolsetRegistry/ToolsetDefinition.h"

#include "PICOOpenXRAndroidToolchainToolset.generated.h"

/**
 * Android toolchain diagnostics and controlled UE Android SDK binding tools.
 */
UCLASS(MinimalAPI)
class UPICOOpenXRAndroidToolchainToolset : public UToolsetDefinition
{
	GENERATED_BODY()

public:
	virtual FString GetToolsetVersion() const override
	{
		return TEXT("0.1");
	}

	/**
	 * Returns a detailed Android environment report for UE/PICO Android packaging.
	 * @return JSON object with UE Android settings, environment variables, executable probes, and expected component state.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|AndroidToolchain")
	static FString GetAndroidEnvironmentReport();

	/**
	 * Returns a read-only setup and repair plan for UE/PICO Android toolchain issues.
	 * @return JSON object with categorized actions for missing Android Studio, SDK, NDK, JDK, adb, licenses, and UE settings.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|AndroidToolchain")
	static FString GetAndroidToolchainFixPlan();

	/**
	 * Applies or previews UE Android SDK path settings for a known-good Android SDK/NDK/JDK installation.
	 * @param SDKPath Android SDK root path.
	 * @param NDKPath Android NDK root path.
	 * @param JavaPath JDK/JBR root path.
	 * @param bDryRun If true, reports the changes without writing config.
	 * @return JSON object with dry-run/apply status, target settings, previous values, and validation results.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|AndroidToolchain")
	static FString ApplyUnrealAndroidSdkSettings(const FString& SDKPath, const FString& NDKPath, const FString& JavaPath, bool bDryRun);
};
