// Copyright 2024 PICO Inc. All Rights Reserved.

#pragma once

#include "ToolsetRegistry/ToolsetDefinition.h"

#include "PICOAndroidDeviceToolset.generated.h"

/**
 * Android device install, launch, logcat, and Unreal Insights helpers for PICO Unreal MCP workflows.
 */
UCLASS(MinimalAPI)
class UPICOAndroidDeviceToolset : public UToolsetDefinition
{
	GENERATED_BODY()

public:
	virtual FString GetToolsetVersion() const override
	{
		return TEXT("0.1");
	}

	/**
	 * Reports adb path resolution and currently connected Android devices.
	 * @return JSON object with adb path, device list, and status.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|AndroidDevice")
	static FString GetAndroidDeviceReport();

	/**
	 * Reports the packaged APK install script and package name that would be used.
	 * @return JSON object with install script candidates, resolved script, package name, and expected APK path.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|AndroidDevice")
	static FString GetPackagedApkInstallPlan();

	/**
	 * Installs the packaged APK using Unreal's generated install script, clears logcat, and launches the app.
	 * @param DeviceSerial Optional adb device serial. Required when multiple devices are connected.
	 * @param bDryRun If true, reports the plan without installing or launching.
	 * @return JSON object with command results, selected device, package name, and launch status.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|AndroidDevice")
	static FString InstallPackagedApkAndLaunch(const FString& DeviceSerial = FString(), bool bDryRun = true);

	/**
	 * Returns a recent adb logcat snapshot.
	 * @param DeviceSerial Optional adb device serial. Required when multiple devices are connected.
	 * @param LineCount Number of recent logcat lines to return. Clamped to a safe range.
	 * @return JSON object with logcat output tail.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|AndroidDevice")
	static FString GetRecentLogcat(const FString& DeviceSerial = FString(), int32 LineCount = 300);

	/**
	 * Starts an Android Unreal Insights trace session by configuring adb reverse and passing trace arguments through the launch intent.
	 * @param DeviceSerial Optional adb device serial. Required when multiple devices are connected.
	 * @param TraceChannels Optional comma-separated trace channels. Defaults to Bookmark,Frame,CPU,GPU,LoadTime,File.
	 * @param bDryRun If true, reports the plan without changing device state.
	 * @return JSON object with trace setup paths, command line, and process results.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|AndroidDevice")
	static FString StartAndroidInsightsTrace(
		const FString& DeviceSerial = FString(),
		const FString& TraceChannels = TEXT("Bookmark,Frame,CPU,GPU,LoadTime,File"),
		bool bDryRun = true);
};
