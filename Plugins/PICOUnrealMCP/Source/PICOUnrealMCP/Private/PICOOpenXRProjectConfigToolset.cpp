// Copyright 2024 PICO Inc. All Rights Reserved.

#include "PICOOpenXRProjectConfigToolset.h"
#include "PICOUnrealMCPPlatformRequirements.h"

#include "AndroidRuntimeSettings.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
FString PICOProjectConfigJsonToString(const TSharedRef<FJsonObject>& Object)
{
	FString Result;
	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Result);
	FJsonSerializer::Serialize(Object, Writer);
	return Result;
}

FString GetProjectDefaultEngineIni()
{
	return FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("DefaultEngine.ini"));
}

void SetProjectConfigRestartAndMCPReconnectFields(const TSharedRef<FJsonObject>& Object, bool bRequiresEditorRestart)
{
	Object->SetBoolField(TEXT("requiresEditorRestart"), bRequiresEditorRestart);
	Object->SetBoolField(TEXT("requiresMCPReconnectAfterRestart"), bRequiresEditorRestart);
	Object->SetBoolField(TEXT("requiresUserConfirmationBeforeContinuing"), bRequiresEditorRestart);
	if (bRequiresEditorRestart)
	{
		Object->SetStringField(
			TEXT("postRestartMCPRecovery"),
			TEXT("After Unreal Editor restarts, reconnect the MCP client before continuing. If using Trae, reconnect the Unreal MCP connection from Trae settings, then ask the developer to confirm before making more Unreal MCP calls."));
		Object->SetStringField(
			TEXT("userConfirmationPrompt"),
			TEXT("Unreal Editor has restarted. Please reconnect the Unreal MCP connection, then confirm so I can continue using Unreal MCP in this same conversation."));
		Object->SetStringField(TEXT("userConfirmationId"), TEXT("unreal_editor_restarted_mcp_reconnected"));

		TArray<TSharedPtr<FJsonValue>> SuggestedButtons;
		SuggestedButtons.Add(MakeShared<FJsonValueString>(TEXT("UE has restarted; MCP is reconnected")));
		SuggestedButtons.Add(MakeShared<FJsonValueString>(TEXT("Not ready yet")));
		Object->SetArrayField(TEXT("suggestedConfirmationButtons"), SuggestedButtons);
	}
}

void AddBoolConfigChange(
	TArray<TSharedPtr<FJsonValue>>& Changes,
	const TCHAR* Section,
	const TCHAR* Key,
	bool bExpectedValue,
	bool bDryRun,
	bool& bOutChanged,
	bool& bOutWriteFailed)
{
	bool bCurrentValue = false;
	const bool bFound = GConfig && GConfig->GetBool(Section, Key, bCurrentValue, GEngineIni);
	const FString PersistentConfigFile = GetProjectDefaultEngineIni();
	const bool bChanged = !bFound || bCurrentValue != bExpectedValue;

	const TSharedRef<FJsonObject> Change = MakeShared<FJsonObject>();
	Change->SetStringField(TEXT("configIni"), TEXT("GEngineIni"));
	Change->SetStringField(TEXT("configFile"), GEngineIni);
	Change->SetStringField(TEXT("persistentConfigFile"), PersistentConfigFile);
	Change->SetStringField(TEXT("configSection"), Section);
	Change->SetStringField(TEXT("configKey"), Key);
	Change->SetBoolField(TEXT("previousValueFound"), bFound);
	Change->SetBoolField(TEXT("previousValue"), bFound && bCurrentValue);
	Change->SetBoolField(TEXT("expectedValue"), bExpectedValue);
	Change->SetBoolField(TEXT("changed"), bChanged);
	Change->SetBoolField(TEXT("written"), false);

	if (bChanged)
	{
		bOutChanged = true;
	}

	if (bChanged && !bDryRun)
	{
		UAndroidRuntimeSettings* RuntimeSettings = GetMutableDefault<UAndroidRuntimeSettings>();
		FBoolProperty* Property = RuntimeSettings
			? FindFProperty<FBoolProperty>(RuntimeSettings->GetClass(), Key)
			: nullptr;
		if (RuntimeSettings && Property && !IFileManager::Get().IsReadOnly(*PersistentConfigFile))
		{
			Property->SetPropertyValue_InContainer(RuntimeSettings, bExpectedValue);
			RuntimeSettings->UpdateSinglePropertyInConfigFile(Property, PersistentConfigFile);

			FConfigFile VerificationConfig;
			VerificationConfig.Read(PersistentConfigFile);
			bool bWrittenValue = !bExpectedValue;
			const bool bPersistentWritten =
				VerificationConfig.GetBool(Section, Key, bWrittenValue) &&
				bWrittenValue == bExpectedValue;
			Change->SetBoolField(TEXT("written"), bPersistentWritten);
			Change->SetBoolField(TEXT("persistentWritten"), bPersistentWritten);
			if (bPersistentWritten)
			{
				if (GConfig)
				{
					GConfig->SetBool(Section, Key, bExpectedValue, GEngineIni);
				}
			}
			else
			{
				Property->SetPropertyValue_InContainer(RuntimeSettings, bCurrentValue);
				bOutWriteFailed = true;
				Change->SetStringField(TEXT("error"), TEXT("Failed to verify the single-property write to DefaultEngine.ini."));
			}
		}
		else
		{
			bOutWriteFailed = true;
			Change->SetStringField(TEXT("error"), TEXT("Android runtime settings, reflected property, or writable DefaultEngine.ini is unavailable."));
		}
	}

	Changes.Add(MakeShared<FJsonValueObject>(Change));
}

void AddIntConfigMinimumChange(
	TArray<TSharedPtr<FJsonValue>>& Changes,
	const TCHAR* Section,
	const TCHAR* Key,
	int32 MinimumValue,
	bool bDryRun,
	bool& bOutChanged,
	bool& bOutWriteFailed)
{
	int32 CurrentValue = 0;
	const bool bFound = GConfig && GConfig->GetInt(Section, Key, CurrentValue, GEngineIni);
	const bool bChanged = !bFound || CurrentValue < MinimumValue;
	const int32 ExpectedValue = bChanged ? MinimumValue : CurrentValue;
	const FString PersistentConfigFile = GetProjectDefaultEngineIni();

	const TSharedRef<FJsonObject> Change = MakeShared<FJsonObject>();
	Change->SetStringField(TEXT("configIni"), TEXT("GEngineIni"));
	Change->SetStringField(TEXT("persistentConfigFile"), PersistentConfigFile);
	Change->SetStringField(TEXT("configSection"), Section);
	Change->SetStringField(TEXT("configKey"), Key);
	Change->SetBoolField(TEXT("previousValueFound"), bFound);
	Change->SetNumberField(TEXT("previousValue"), CurrentValue);
	Change->SetNumberField(TEXT("minimumValue"), MinimumValue);
	Change->SetNumberField(TEXT("expectedValue"), ExpectedValue);
	Change->SetBoolField(TEXT("changed"), bChanged);
	Change->SetBoolField(TEXT("written"), false);

	if (bChanged)
	{
		bOutChanged = true;
	}

	if (bChanged && !bDryRun)
	{
		UAndroidRuntimeSettings* RuntimeSettings = GetMutableDefault<UAndroidRuntimeSettings>();
		FIntProperty* Property = RuntimeSettings
			? FindFProperty<FIntProperty>(RuntimeSettings->GetClass(), Key)
			: nullptr;
		if (RuntimeSettings && Property && !IFileManager::Get().IsReadOnly(*PersistentConfigFile))
		{
			Property->SetPropertyValue_InContainer(RuntimeSettings, ExpectedValue);
			RuntimeSettings->UpdateSinglePropertyInConfigFile(Property, PersistentConfigFile);

			FConfigFile VerificationConfig;
			VerificationConfig.Read(PersistentConfigFile);
			int32 WrittenValue = 0;
			const bool bPersistentWritten =
				VerificationConfig.GetInt(Section, Key, WrittenValue) &&
				WrittenValue >= MinimumValue;
			Change->SetBoolField(TEXT("written"), bPersistentWritten);
			Change->SetBoolField(TEXT("persistentWritten"), bPersistentWritten);
			if (bPersistentWritten)
			{
				if (GConfig)
				{
					GConfig->SetInt(Section, Key, ExpectedValue, GEngineIni);
				}
			}
			else
			{
				Property->SetPropertyValue_InContainer(RuntimeSettings, CurrentValue);
				bOutWriteFailed = true;
				Change->SetStringField(TEXT("error"), TEXT("Failed to verify the single-property integer write to DefaultEngine.ini."));
			}
		}
		else
		{
			bOutWriteFailed = true;
			Change->SetStringField(TEXT("error"), TEXT("Android runtime settings, reflected property, or writable DefaultEngine.ini is unavailable."));
		}
	}

	Changes.Add(MakeShared<FJsonValueObject>(Change));
}
} // namespace

FString UPICOOpenXRProjectConfigToolset::ApplyAndroidPackagingBaseline(bool bDryRun)
{
	static const TCHAR* AndroidSection = TEXT("/Script/AndroidRuntimeSettings.AndroidRuntimeSettings");

	TArray<TSharedPtr<FJsonValue>> Changes;
	bool bHasChanges = false;
	bool bWriteFailed = false;
	const FPICOOpenXRRequirements PICORequirements = GetPICOOpenXRRequirements();
	const bool bRequirementsResolved = PICORequirements.bLoadedAndroidApiRequirements;
	const bool bEffectiveDryRun = bDryRun || !bRequirementsResolved;

	AddBoolConfigChange(Changes, AndroidSection, TEXT("bPackageForOpenXRImmersive"), true, bEffectiveDryRun, bHasChanges, bWriteFailed);
	AddBoolConfigChange(Changes, AndroidSection, TEXT("bBuildForArm64"), true, bEffectiveDryRun, bHasChanges, bWriteFailed);
	AddBoolConfigChange(Changes, AndroidSection, TEXT("bBuildForX8664"), false, bEffectiveDryRun, bHasChanges, bWriteFailed);
	AddBoolConfigChange(Changes, AndroidSection, TEXT("bSupportsVulkan"), true, bEffectiveDryRun, bHasChanges, bWriteFailed);
	AddBoolConfigChange(Changes, AndroidSection, TEXT("bBuildForES31"), false, bEffectiveDryRun, bHasChanges, bWriteFailed);
	if (bRequirementsResolved)
	{
		AddIntConfigMinimumChange(
			Changes,
			AndroidSection,
			TEXT("MinSDKVersion"),
			PICORequirements.MinimumAndroidApiLevel,
			bEffectiveDryRun,
			bHasChanges,
			bWriteFailed);
		AddIntConfigMinimumChange(
			Changes,
			AndroidSection,
			TEXT("TargetSDKVersion"),
			PICORequirements.TargetAndroidApiLevel,
			bEffectiveDryRun,
			bHasChanges,
			bWriteFailed);
	}

	if (!bEffectiveDryRun && GConfig)
	{
		GConfig->Flush(false, GEngineIni);
	}

	const TSharedRef<FJsonObject> Summary = MakeShared<FJsonObject>();
	Summary->SetBoolField(TEXT("dryRun"), bDryRun);
	Summary->SetBoolField(TEXT("requirementsResolved"), bRequirementsResolved);
	Summary->SetBoolField(TEXT("hasChanges"), bHasChanges);
	Summary->SetBoolField(TEXT("writeFailed"), bWriteFailed);
	Summary->SetNumberField(TEXT("changeCount"), Changes.Num());
	SetProjectConfigRestartAndMCPReconnectFields(Summary, false);

	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetNumberField(TEXT("schemaVersion"), 1);
	Result->SetStringField(TEXT("toolset"), TEXT("PICOUnrealMCP.PICOOpenXRProjectConfigToolset"));
	Result->SetStringField(TEXT("tool"), TEXT("ApplyAndroidPackagingBaseline"));
	Result->SetStringField(
		TEXT("status"),
		!bRequirementsResolved
			? TEXT("error")
			: (bWriteFailed ? TEXT("error") : (bDryRun ? TEXT("dryRun") : TEXT("applied"))));
	Result->SetStringField(TEXT("scope"), TEXT("Android packaging baseline"));
	Result->SetStringField(TEXT("metaQuestPackagingRecommendation"), TEXT("bPackageForMetaQuest is optional for PICO OpenXR. Enable it only when the same APK intentionally targets Meta Quest."));
	Result->SetStringField(TEXT("picoOpenXRVersion"), PICORequirements.VersionName);
	Result->SetStringField(TEXT("picoOpenXRRequirementsSource"), PICORequirements.VerificationSourceFile);
	Result->SetBoolField(TEXT("picoOpenXRRequirementsLoaded"), bRequirementsResolved);
	if (!bRequirementsResolved)
	{
		Result->SetStringField(TEXT("error"), TEXT("Could not resolve Android API requirements from the current PICOOpenXR source. No API-level values were guessed."));
	}
	Result->SetBoolField(TEXT("containsWriteOperations"), !bEffectiveDryRun);
	SetProjectConfigRestartAndMCPReconnectFields(Result, false);
	Result->SetStringField(TEXT("postApplyNote"), TEXT("No editor restart is normally required for this Android packaging baseline. Re-run GetProjectHealthCheck before packaging."));
	Result->SetStringField(TEXT("verificationTool"), TEXT("PICOUnrealMCP.PICOOpenXRDiagnosticToolset.GetProjectHealthCheck"));
	Result->SetObjectField(TEXT("summary"), Summary);
	Result->SetArrayField(TEXT("changes"), Changes);
	return PICOProjectConfigJsonToString(Result);
}
