// Copyright 2024 PICO Inc. All Rights Reserved.

#include "PICOAndroidDeviceToolset.h"
#include "PICOOpenXRDiagnosticToolset.h"
#include "PICOOpenXRProjectConfigToolset.h"
#include "PICOUnrealMCPPlatformRequirements.h"

#include "Misc/AutomationTest.h"
#include "Misc/EngineVersion.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPICOEngineRequirementsTest,
	"PICOUnrealMCP.PlatformRequirements.EngineFiles",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPICOEngineRequirementsTest::RunTest(const FString& Parameters)
{
	const FPICOAndroidRequirements Android = GetPICOAndroidRequirements();
	TestTrue(TEXT("Android requirements are loaded from this engine"), Android.bLoadedFromEngine);
	TestTrue(TEXT("Android setup defaults are loaded from this engine"), Android.bLoadedFromSetupScript);
	TestFalse(TEXT("Android platform is populated"), Android.Platform.IsEmpty());
	TestFalse(TEXT("Android build tools are populated"), Android.BuildTools.IsEmpty());
	TestFalse(TEXT("Android NDK is populated"), Android.Ndk.IsEmpty());
	TestTrue(TEXT("Java requirement is loaded from this engine"), Android.bLoadedJavaRequirement);
	TestTrue(TEXT("Minimum Java major is populated"), Android.MinimumJavaMajor > 0);
	TestTrue(TEXT("Default Android API levels are loaded from this engine"), Android.bLoadedDefaultApiLevels);
	TestFalse(TEXT("Default SDK API level is populated"), Android.DefaultSDKApiLevel.IsEmpty());
	TestFalse(TEXT("Default NDK API level is populated"), Android.DefaultNdkApiLevel.IsEmpty());

	const FPICOWindowsCompilerRequirements Windows = GetPICOWindowsCompilerRequirements();
	TestTrue(TEXT("Windows compiler requirements are loaded from this engine"), Windows.bLoadedFromEngine);
	TestFalse(TEXT("Minimum MSVC version is populated"), Windows.MinimumVersion.IsEmpty());
	TestTrue(TEXT("Engine minimum MSVC version is accepted"), IsPICOMsvcVersionSupported(Windows.MinimumVersion, Windows));
	if (!Windows.BannedVersionRanges.IsEmpty())
	{
		FString BannedVersion;
		Windows.BannedVersionRanges[0].Split(TEXT("-"), &BannedVersion, nullptr);
		TestTrue(TEXT("Engine-declared banned MSVC version is rejected"), !IsPICOMsvcVersionSupported(BannedVersion, Windows));
	}

	const FPICOOpenXRRequirements PICOOpenXR = GetPICOOpenXRRequirements();
	TestTrue(TEXT("Current PICOOpenXR plugin is found"), PICOOpenXR.bPluginFound);
	TestFalse(TEXT("Current PICOOpenXR version is populated"), PICOOpenXR.VersionName.IsEmpty());
	TestTrue(TEXT("Android API requirements are loaded from current PICOOpenXR source"), PICOOpenXR.bLoadedAndroidApiRequirements);
	TestTrue(TEXT("PICO minimum API is populated"), PICOOpenXR.MinimumAndroidApiLevel > 0);
	TestTrue(TEXT("PICO target API is populated"), PICOOpenXR.TargetAndroidApiLevel > 0);

	const FPICOUnrealMCPVersionInfo MCPVersion = GetPICOUnrealMCPVersionInfo();
	TestTrue(TEXT("Current PICOUnrealMCP plugin is found"), MCPVersion.bPluginFound);
	TestFalse(TEXT("PICOUnrealMCP declares its target engine"), MCPVersion.DeclaredEngineVersion.IsEmpty());
	FEngineVersion DeclaredEngine;
	TestTrue(TEXT("PICOUnrealMCP target engine is parseable"), FEngineVersion::Parse(MCPVersion.DeclaredEngineVersion, DeclaredEngine));
	TestEqual(TEXT("Running engine major matches PICOUnrealMCP"), FEngineVersion::Current().GetMajor(), DeclaredEngine.GetMajor());
	TestEqual(TEXT("Running engine minor matches PICOUnrealMCP"), FEngineVersion::Current().GetMinor(), DeclaredEngine.GetMinor());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPICODeviceToolDefaultsTest,
	"PICOUnrealMCP.ToolSchema.DeviceDefaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPICODeviceToolDefaultsTest::RunTest(const FString& Parameters)
{
	UFunction* InstallFunction = UPICOAndroidDeviceToolset::StaticClass()->FindFunctionByName(TEXT("InstallPackagedApkAndLaunch"));
	UFunction* TraceFunction = UPICOAndroidDeviceToolset::StaticClass()->FindFunctionByName(TEXT("StartAndroidInsightsTrace"));
	TestNotNull(TEXT("Install function is reflected"), InstallFunction);
	TestNotNull(TEXT("Trace function is reflected"), TraceFunction);
	if (InstallFunction)
	{
		TestTrue(TEXT("Install DeviceSerial is optional"), InstallFunction->HasMetaData(TEXT("CPP_Default_DeviceSerial")));
	}
	if (TraceFunction)
	{
		TestTrue(TEXT("Trace DeviceSerial is optional"), TraceFunction->HasMetaData(TEXT("CPP_Default_DeviceSerial")));
		TestTrue(TEXT("Trace channels have a reflected default"), TraceFunction->HasMetaData(TEXT("CPP_Default_TraceChannels")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPICODiagnosticContractTest,
	"PICOUnrealMCP.Diagnostics.CurrentSourceContract",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPICODiagnosticContractTest::RunTest(const FString& Parameters)
{
	TSharedPtr<FJsonObject> Health;
	TestTrue(
		TEXT("Health report is valid JSON"),
		FJsonSerializer::Deserialize(
			TJsonReaderFactory<>::Create(UPICOOpenXRDiagnosticToolset::GetProjectHealthCheck()),
			Health));
	if (!Health.IsValid())
	{
		return false;
	}

	const TArray<TSharedPtr<FJsonValue>>* Checks = nullptr;
	TestTrue(TEXT("Health report has checks"), Health->TryGetArrayField(TEXT("checks"), Checks));
	if (!Checks)
	{
		return false;
	}

	TMap<FString, FString> StatusById;
	for (const TSharedPtr<FJsonValue>& CheckValue : *Checks)
	{
		const TSharedPtr<FJsonObject> Check = CheckValue.IsValid() ? CheckValue->AsObject() : nullptr;
		if (Check.IsValid())
		{
			StatusById.Add(Check->GetStringField(TEXT("id")), Check->GetStringField(TEXT("status")));
		}
	}

	TestEqual(TEXT("Meta Quest packaging is informational"), StatusById.FindRef(TEXT("android.package_for_meta_quest.enabled")), FString(TEXT("info")));
	TestTrue(TEXT("Current PICO API requirement check is present"), StatusById.Contains(TEXT("android.pico_api_minimums")));
	TestTrue(TEXT("Post-processing alpha check is present"), StatusById.Contains(TEXT("render.post_processing_propagate_alpha.enabled")));
	TestEqual(TEXT("Current engine-compatible MSVC toolchain passes diagnostics"), StatusById.FindRef(TEXT("host.cpp_toolchain.available")), FString(TEXT("pass")));
	TestEqual(TEXT("Current PICOOpenXR engine declaration matches"), StatusById.FindRef(TEXT("engine.version.supported")), FString(TEXT("pass")));

	TSharedPtr<FJsonObject> Baseline;
	TestTrue(
		TEXT("Packaging baseline dry-run is valid JSON"),
		FJsonSerializer::Deserialize(
			TJsonReaderFactory<>::Create(UPICOOpenXRProjectConfigToolset::ApplyAndroidPackagingBaseline(true)),
			Baseline));
	const TArray<TSharedPtr<FJsonValue>>* Changes = nullptr;
	if (Baseline.IsValid() && Baseline->TryGetArrayField(TEXT("changes"), Changes) && Changes)
	{
		TSet<FString> ConfigKeys;
		const bool bContainsMetaQuestWrite = Changes->ContainsByPredicate([](const TSharedPtr<FJsonValue>& ChangeValue)
		{
			const TSharedPtr<FJsonObject> Change = ChangeValue.IsValid() ? ChangeValue->AsObject() : nullptr;
			return Change.IsValid() && Change->GetStringField(TEXT("configKey")) == TEXT("bPackageForMetaQuest");
		});
		for (const TSharedPtr<FJsonValue>& ChangeValue : *Changes)
		{
			const TSharedPtr<FJsonObject> Change = ChangeValue.IsValid() ? ChangeValue->AsObject() : nullptr;
			if (Change.IsValid())
			{
				ConfigKeys.Add(Change->GetStringField(TEXT("configKey")));
			}
		}
		TestFalse(TEXT("Packaging baseline does not write Meta Quest packaging"), bContainsMetaQuestWrite);
		TestTrue(TEXT("Packaging baseline enforces PICO minimum SDK"), ConfigKeys.Contains(TEXT("MinSDKVersion")));
		TestTrue(TEXT("Packaging baseline enforces PICO target SDK"), ConfigKeys.Contains(TEXT("TargetSDKVersion")));
	}
	else
	{
		AddError(TEXT("Packaging baseline dry-run has no changes array."));
	}
	return true;
}

#endif
