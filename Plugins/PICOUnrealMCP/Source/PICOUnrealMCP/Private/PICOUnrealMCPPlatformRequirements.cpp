// Copyright 2024 PICO Inc. All Rights Reserved.

#include "PICOUnrealMCPPlatformRequirements.h"

#include "Interfaces/IPluginManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
bool LoadJsonObject(const FString& FileName, TSharedPtr<FJsonObject>& OutObject)
{
	FString Contents;
	if (!FFileHelper::LoadFileToString(Contents, *FileName))
	{
		return false;
	}

	return FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Contents), OutObject) && OutObject.IsValid();
}

TArray<int32> ParseVersionParts(const FString& Version)
{
	TArray<FString> Strings;
	Version.ParseIntoArray(Strings, TEXT("."), true);

	TArray<int32> Parts;
	for (const FString& String : Strings)
	{
		int32 Value = 0;
		if (!LexTryParseString(Value, *String))
		{
			break;
		}
		Parts.Add(Value);
	}
	return Parts;
}

int32 CompareVersions(const FString& Left, const FString& Right)
{
	const TArray<int32> LeftParts = ParseVersionParts(Left);
	const TArray<int32> RightParts = ParseVersionParts(Right);
	const int32 PartCount = FMath::Max(LeftParts.Num(), RightParts.Num());
	for (int32 Index = 0; Index < PartCount; ++Index)
	{
		const int32 LeftValue = LeftParts.IsValidIndex(Index) ? LeftParts[Index] : 0;
		const int32 RightValue = RightParts.IsValidIndex(Index) ? RightParts[Index] : 0;
		if (LeftValue != RightValue)
		{
			return LeftValue < RightValue ? -1 : 1;
		}
	}
	return 0;
}

bool ReadSetupAndroidDefault(const FString& Contents, const FString& VariableName, FString& OutValue)
{
	TArray<FString> Lines;
	Contents.ParseIntoArrayLines(Lines);
	const FString Assignment = FString::Printf(TEXT("%s="), *VariableName);
	for (FString Line : Lines)
	{
		Line.TrimStartAndEndInline();
		const int32 AssignmentIndex = Line.Find(Assignment, ESearchCase::IgnoreCase);
		if (AssignmentIndex == INDEX_NONE)
		{
			continue;
		}

		FString Value = Line.Mid(AssignmentIndex + Assignment.Len()).TrimStartAndEnd();
		Value.RemoveFromStart(TEXT("\""));
		Value.RemoveFromEnd(TEXT("\""));
		if (!Value.IsEmpty() && !Value.Contains(TEXT("%")) && !Value.Contains(TEXT("$")) && !Value.Contains(TEXT("{")))
		{
			OutValue = Value;
			return true;
		}
	}
	return false;
}

bool ReadIntegerAfterToken(const FString& Contents, const FString& Token, int32& OutValue)
{
	const int32 TokenIndex = Contents.Find(Token, ESearchCase::CaseSensitive);
	if (TokenIndex == INDEX_NONE)
	{
		return false;
	}

	int32 Cursor = TokenIndex + Token.Len();
	while (Cursor < Contents.Len() && Contents[Cursor] != TEXT('\n') && Contents[Cursor] != TEXT('\r') && !FChar::IsDigit(Contents[Cursor]))
	{
		++Cursor;
	}
	if (Cursor >= Contents.Len() || Contents[Cursor] == TEXT('\n') || Contents[Cursor] == TEXT('\r'))
	{
		return false;
	}
	const int32 Start = Cursor;
	while (Cursor < Contents.Len() && FChar::IsDigit(Contents[Cursor]))
	{
		++Cursor;
	}
	return Cursor > Start && LexTryParseString(OutValue, *Contents.Mid(Start, Cursor - Start));
}
}

FPICOAndroidRequirements GetPICOAndroidRequirements()
{
	FPICOAndroidRequirements Result;
	Result.SourceFile = FPaths::Combine(FPaths::EngineConfigDir(), TEXT("Android"), TEXT("Android_SDK.json"));

	TSharedPtr<FJsonObject> Json;
	if (LoadJsonObject(Result.SourceFile, Json))
	{
		const bool bReadPlatform = Json->TryGetStringField(TEXT("platforms"), Result.Platform);
		const bool bReadBuildTools = Json->TryGetStringField(TEXT("build-tools"), Result.BuildTools);
		const bool bReadCMake = Json->TryGetStringField(TEXT("cmake"), Result.CMake);
		const bool bReadNdk = Json->TryGetStringField(TEXT("ndk"), Result.Ndk);
		Result.bLoadedFromAndroidSdkJson =
			bReadPlatform && !Result.Platform.IsEmpty() &&
			bReadBuildTools && !Result.BuildTools.IsEmpty() &&
			bReadCMake && !Result.CMake.IsEmpty() &&
			bReadNdk && !Result.Ndk.IsEmpty();
	}

#if PLATFORM_WINDOWS
	Result.SetupScript = FPaths::Combine(FPaths::EngineDir(), TEXT("Extras"), TEXT("Android"), TEXT("SetupAndroid.bat"));
#elif PLATFORM_MAC
	Result.SetupScript = FPaths::Combine(FPaths::EngineDir(), TEXT("Extras"), TEXT("Android"), TEXT("SetupAndroid.command"));
#else
	Result.SetupScript = FPaths::Combine(FPaths::EngineDir(), TEXT("Extras"), TEXT("Android"), TEXT("SetupAndroid.sh"));
#endif
	FString SetupContents;
	if (FFileHelper::LoadFileToString(SetupContents, *Result.SetupScript))
	{
		FString SetupPlatform;
		FString SetupBuildTools;
		FString SetupCMake;
		FString SetupNdk;
		bool bReadAnyValue = false;
		bReadAnyValue |= ReadSetupAndroidDefault(SetupContents, TEXT("PLATFORMS_VERSION"), SetupPlatform);
		bReadAnyValue |= ReadSetupAndroidDefault(SetupContents, TEXT("BUILDTOOLS_VERSION"), SetupBuildTools);
		bReadAnyValue |= ReadSetupAndroidDefault(SetupContents, TEXT("CMAKE_VERSION"), SetupCMake);
		bReadAnyValue |= ReadSetupAndroidDefault(SetupContents, TEXT("NDK_VERSION"), SetupNdk);
		Result.bLoadedFromSetupScript = bReadAnyValue;
		if (Result.Platform.IsEmpty())
		{
			Result.Platform = SetupPlatform;
		}
		if (Result.BuildTools.IsEmpty())
		{
			Result.BuildTools = SetupBuildTools;
		}
		if (Result.CMake.IsEmpty())
		{
			Result.CMake = SetupCMake;
		}
		if (Result.Ndk.IsEmpty())
		{
			Result.Ndk = SetupNdk;
		}
	}
	Result.bLoadedFromEngine =
		(Result.bLoadedFromAndroidSdkJson || Result.bLoadedFromSetupScript) &&
		!Result.Platform.IsEmpty() &&
		!Result.BuildTools.IsEmpty() &&
		!Result.CMake.IsEmpty() &&
		!Result.Ndk.IsEmpty();

	Result.JavaRequirementSource = FPaths::Combine(
		FPaths::EngineDir(),
		TEXT("Source"),
		TEXT("Programs"),
		TEXT("UnrealBuildTool"),
		TEXT("Platform"),
		TEXT("Android"),
		TEXT("AndroidPlatformSDK.cs"));
	FString AndroidPlatformSDKSource;
	if (FFileHelper::LoadFileToString(AndroidPlatformSDKSource, *Result.JavaRequirementSource))
	{
		Result.bLoadedJavaRequirement = ReadIntegerAfterToken(
			AndroidPlatformSDKSource,
			TEXT("if (JavaVersion <"),
			Result.MinimumJavaMajor);
	}

	Result.BaseEngineConfig = FPaths::Combine(FPaths::EngineConfigDir(), TEXT("BaseEngine.ini"));
	FConfigFile BaseEngineConfig;
	BaseEngineConfig.Read(Result.BaseEngineConfig);
	static const TCHAR* AndroidSDKSettingsSection = TEXT("/Script/AndroidPlatformEditor.AndroidSDKSettings");
	const bool bReadSDKApiLevel = BaseEngineConfig.GetString(
		AndroidSDKSettingsSection,
		TEXT("SDKAPILevel"),
		Result.DefaultSDKApiLevel);
	const bool bReadNdkApiLevel = BaseEngineConfig.GetString(
		AndroidSDKSettingsSection,
		TEXT("NDKAPILevel"),
		Result.DefaultNdkApiLevel);
	Result.bLoadedDefaultApiLevels = bReadSDKApiLevel && bReadNdkApiLevel;
	return Result;
}

FPICOWindowsCompilerRequirements GetPICOWindowsCompilerRequirements()
{
	FPICOWindowsCompilerRequirements Result;
	Result.SourceFile = FPaths::Combine(FPaths::EngineConfigDir(), TEXT("Windows"), TEXT("Windows_SDK.json"));

	TSharedPtr<FJsonObject> Json;
	if (LoadJsonObject(Result.SourceFile, Json))
	{
		const bool bReadMinimumVersion = Json->TryGetStringField(TEXT("MinimumVisualCppVersion"), Result.MinimumVersion);
		const TArray<TSharedPtr<FJsonValue>>* BannedRanges = nullptr;
		if (Json->TryGetArrayField(TEXT("BannedVisualCppVersions"), BannedRanges))
		{
			for (const TSharedPtr<FJsonValue>& Range : *BannedRanges)
			{
				FString Value;
				if (Range.IsValid() && Range->TryGetString(Value))
				{
					Result.BannedVersionRanges.Add(Value);
				}
			}
		}
		Result.bLoadedFromEngine = bReadMinimumVersion && !Result.MinimumVersion.IsEmpty();
	}
	return Result;
}

FPICOOpenXRRequirements GetPICOOpenXRRequirements()
{
	FPICOOpenXRRequirements Result;
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("PICOOpenXR"));
	if (!Plugin.IsValid())
	{
		return Result;
	}

	Result.bPluginFound = true;
	Result.VersionName = Plugin->GetDescriptor().VersionName;
	Result.DeclaredEngineVersion = Plugin->GetDescriptor().EngineVersion;
	Result.DescriptorFile = Plugin->GetDescriptorFileName();
	Result.VerificationSourceFile = FPaths::Combine(
		Plugin->GetBaseDir(),
		TEXT("Source"),
		TEXT("PICOOpenXRPortal"),
		TEXT("Private"),
		TEXT("PICO_VerificationObject.h"));

	FString VerificationSource;
	if (FFileHelper::LoadFileToString(VerificationSource, *Result.VerificationSourceFile))
	{
		const bool bReadMinimum = ReadIntegerAfterToken(
			VerificationSource,
			TEXT("constexpr int32 MinAndroidAPILevel ="),
			Result.MinimumAndroidApiLevel);
		const bool bReadTarget = ReadIntegerAfterToken(
			VerificationSource,
			TEXT("constexpr int32 TargetAndroidAPILevel ="),
			Result.TargetAndroidApiLevel);
		Result.bLoadedAndroidApiRequirements = bReadMinimum && bReadTarget;
	}
	return Result;
}

FPICOUnrealMCPVersionInfo GetPICOUnrealMCPVersionInfo()
{
	FPICOUnrealMCPVersionInfo Result;
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("PICOUnrealMCP"));
	if (!Plugin.IsValid())
	{
		return Result;
	}

	Result.bPluginFound = true;
	Result.VersionName = Plugin->GetDescriptor().VersionName;
	Result.DeclaredEngineVersion = Plugin->GetDescriptor().EngineVersion;
	Result.DescriptorFile = Plugin->GetDescriptorFileName();
	return Result;
}

bool IsPICOVersionAtLeast(const FString& Version, const FString& MinimumVersion)
{
	return !ParseVersionParts(Version).IsEmpty() && CompareVersions(Version, MinimumVersion) >= 0;
}

bool IsPICOVersionInRange(const FString& Version, const FString& VersionRange)
{
	FString Minimum;
	FString Maximum;
	if (!VersionRange.Split(TEXT("-"), &Minimum, &Maximum))
	{
		return CompareVersions(Version, VersionRange) == 0;
	}
	return CompareVersions(Version, Minimum) >= 0 && CompareVersions(Version, Maximum) <= 0;
}

bool IsPICOMsvcVersionSupported(const FString& Version, const FPICOWindowsCompilerRequirements& Requirements)
{
	if (!Requirements.bLoadedFromEngine || Requirements.MinimumVersion.IsEmpty() ||
		!IsPICOVersionAtLeast(Version, Requirements.MinimumVersion))
	{
		return false;
	}

	return !Requirements.BannedVersionRanges.ContainsByPredicate([&Version](const FString& Range)
	{
		return IsPICOVersionInRange(Version, Range);
	});
}

bool GetPICOJavaMajorVersion(const FString& JavaRoot, int32& OutMajorVersion, FString& OutVersionString)
{
	OutMajorVersion = 0;
	OutVersionString.Reset();

	FString ReleaseContents;
	if (!FFileHelper::LoadFileToString(ReleaseContents, *FPaths::Combine(JavaRoot, TEXT("release"))))
	{
		return false;
	}

	TArray<FString> Lines;
	ReleaseContents.ParseIntoArrayLines(Lines);
	for (FString Line : Lines)
	{
		Line.TrimStartAndEndInline();
		if (!Line.StartsWith(TEXT("JAVA_VERSION=")))
		{
			continue;
		}

		OutVersionString = Line.Mid(UE_ARRAY_COUNT(TEXT("JAVA_VERSION=")) - 1);
		OutVersionString.RemoveFromStart(TEXT("\""));
		OutVersionString.RemoveFromEnd(TEXT("\""));

		TArray<FString> Parts;
		OutVersionString.ParseIntoArray(Parts, TEXT("."), true);
		if (Parts.IsEmpty())
		{
			return false;
		}

		int32 FirstPart = 0;
		if (!LexTryParseString(FirstPart, *Parts[0]))
		{
			return false;
		}

		if (FirstPart == 1 && Parts.Num() > 1)
		{
			return LexTryParseString(OutMajorVersion, *Parts[1]);
		}

		OutMajorVersion = FirstPart;
		return true;
	}
	return false;
}
