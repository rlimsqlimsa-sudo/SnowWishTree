// Copyright 2024 PICO Inc. All Rights Reserved.

#include "PICOOpenXRAndroidToolchainToolset.h"
#include "PICOUnrealMCPPlatformRequirements.h"

#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/EngineVersion.h"
#include "Misc/Paths.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
static const TCHAR* PICOAndroidToolchainSDKSettingsSection = TEXT("/Script/AndroidPlatformEditor.AndroidSDKSettings");
static const TCHAR* PICOAndroidToolchainRuntimeSettingsSection = TEXT("/Script/AndroidRuntimeSettings.AndroidRuntimeSettings");

const FPICOAndroidRequirements& GetAndroidRequirements()
{
	static const FPICOAndroidRequirements Requirements = GetPICOAndroidRequirements();
	return Requirements;
}

void SetAndroidToolchainRestartAndMCPReconnectFields(const TSharedRef<FJsonObject>& Object, bool bRequiresEditorRestart)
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

FString PICOAndroidToolchainJsonToString(const TSharedRef<FJsonObject>& Object)
{
	FString Result;
	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Result);
	FJsonSerializer::Serialize(Object, Writer);
	return Result;
}

FString PICOAndroidToolchainTrimPathValue(const FString& InValue)
{
	FString Result = InValue.TrimStartAndEnd();
	Result.RemoveFromStart(TEXT("\""));
	Result.RemoveFromEnd(TEXT("\""));
	const bool bIsUncPath = Result.StartsWith(TEXT("\\\\")) || Result.StartsWith(TEXT("//"));
	FPaths::NormalizeFilename(Result);
	FPaths::RemoveDuplicateSlashes(Result);
	if (bIsUncPath && Result.StartsWith(TEXT("/")) && !Result.StartsWith(TEXT("//")))
	{
		Result = FString::Printf(TEXT("/%s"), *Result);
	}
	Result.RemoveFromEnd(TEXT("/"));
	return Result;
}

FString PICOAndroidToolchainTrimDirectoryPathConfigValue(const FString& InValue)
{
	FString Result = InValue.TrimStartAndEnd();
	const int32 PathKeyIndex = Result.Find(TEXT("Path="), ESearchCase::IgnoreCase);
	if (PathKeyIndex != INDEX_NONE)
	{
		Result = Result.Mid(PathKeyIndex + UE_ARRAY_COUNT(TEXT("Path=")) - 1);
		Result.RemoveFromEnd(TEXT(")"));
	}

	return PICOAndroidToolchainTrimPathValue(Result);
}

bool PICOAndroidToolchainDirectoryExists(const FString& Path)
{
	return !Path.IsEmpty() && IFileManager::Get().DirectoryExists(*Path);
}

bool PICOAndroidToolchainFileExists(const FString& Path)
{
	return !Path.IsEmpty() && IFileManager::Get().FileExists(*Path);
}

FString GetEnvPath(const TCHAR* Name)
{
	return PICOAndroidToolchainTrimPathValue(FPlatformMisc::GetEnvironmentVariable(Name));
}

bool PICOAndroidToolchainGetConfigStringValue(const TCHAR* Section, const TCHAR* Key, const FString& IniFile, FString& OutValue)
{
	OutValue.Reset();
	return GConfig && GConfig->GetString(Section, Key, OutValue, IniFile);
}

FString FormatDirectoryPathConfigValue(const FString& Path)
{
	return FString::Printf(TEXT("(Path=\"%s\")"), *PICOAndroidToolchainTrimPathValue(Path));
}

FString GetJavaExecutablePath(const FString& JavaPath)
{
#if PLATFORM_WINDOWS
	return FPaths::Combine(JavaPath, TEXT("bin"), TEXT("java.exe"));
#else
	return FPaths::Combine(JavaPath, TEXT("bin"), TEXT("java"));
#endif
}

FString GetAdbExecutablePath(const FString& SDKPath)
{
#if PLATFORM_WINDOWS
	return FPaths::Combine(SDKPath, TEXT("platform-tools"), TEXT("adb.exe"));
#else
	return FPaths::Combine(SDKPath, TEXT("platform-tools"), TEXT("adb"));
#endif
}

FString GetSdkManagerPath(const FString& SDKPath)
{
#if PLATFORM_WINDOWS
	const FString LatestPath = FPaths::Combine(SDKPath, TEXT("cmdline-tools"), TEXT("latest"), TEXT("bin"), TEXT("sdkmanager.bat"));
	const FString LegacyPath = FPaths::Combine(SDKPath, TEXT("tools"), TEXT("bin"), TEXT("sdkmanager.bat"));
#else
	const FString LatestPath = FPaths::Combine(SDKPath, TEXT("cmdline-tools"), TEXT("latest"), TEXT("bin"), TEXT("sdkmanager"));
	const FString LegacyPath = FPaths::Combine(SDKPath, TEXT("tools"), TEXT("bin"), TEXT("sdkmanager"));
#endif
	return PICOAndroidToolchainFileExists(LatestPath) ? LatestPath : LegacyPath;
}

bool PICOAndroidToolchainExecuteProcess(const FString& ExecutablePath, const FString& Arguments, int32& OutReturnCode, FString& OutStdOut, FString& OutStdErr)
{
	if (!PICOAndroidToolchainFileExists(ExecutablePath))
	{
		OutReturnCode = -1;
		OutStdOut.Empty();
		OutStdErr = FString::Printf(TEXT("Executable not found: %s"), *ExecutablePath);
		return false;
	}

#if PLATFORM_WINDOWS
	if (ExecutablePath.EndsWith(TEXT(".bat"), ESearchCase::IgnoreCase) || ExecutablePath.EndsWith(TEXT(".cmd"), ESearchCase::IgnoreCase))
	{
		FString CommandInterpreter = FPlatformMisc::GetEnvironmentVariable(TEXT("ComSpec"));
		if (CommandInterpreter.IsEmpty())
		{
			CommandInterpreter = TEXT("cmd.exe");
		}

		const FString CommandArguments = FString::Printf(TEXT("/C \"\"%s\" %s\""), *ExecutablePath, *Arguments);
		return FPlatformProcess::ExecProcess(*CommandInterpreter, *CommandArguments, &OutReturnCode, &OutStdOut, &OutStdErr);
	}
#endif

	return FPlatformProcess::ExecProcess(*ExecutablePath, *Arguments, &OutReturnCode, &OutStdOut, &OutStdErr);
}

TSharedRef<FJsonObject> ProbeExecutable(const FString& Name, const FString& ExecutablePath, const FString& VersionArguments)
{
	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetStringField(TEXT("name"), Name);
	Result->SetStringField(TEXT("path"), ExecutablePath);
	Result->SetBoolField(TEXT("exists"), PICOAndroidToolchainFileExists(ExecutablePath));

	int32 ReturnCode = -1;
	FString StdOut;
	FString StdErr;
	const bool bRan = PICOAndroidToolchainExecuteProcess(ExecutablePath, VersionArguments, ReturnCode, StdOut, StdErr);
	Result->SetBoolField(TEXT("ran"), bRan);
	Result->SetNumberField(TEXT("returnCode"), ReturnCode);
	Result->SetStringField(TEXT("stdout"), StdOut.Left(1024));
	Result->SetStringField(TEXT("stderr"), StdErr.Left(1024));
	return Result;
}

FString FindExecutableOnPath(const FString& ExecutableName)
{
#if PLATFORM_WINDOWS
	const FString WherePath = FPaths::Combine(FPlatformMisc::GetEnvironmentVariable(TEXT("SystemRoot")), TEXT("System32"), TEXT("where.exe"));
	int32 ReturnCode = -1;
	FString StdOut;
	FString StdErr;
	if (PICOAndroidToolchainExecuteProcess(WherePath, ExecutableName, ReturnCode, StdOut, StdErr) && ReturnCode == 0)
	{
		TArray<FString> Lines;
		StdOut.ParseIntoArrayLines(Lines, true);
		return Lines.Num() > 0 ? PICOAndroidToolchainTrimPathValue(Lines[0]) : FString();
	}
#endif
	return FString();
}

struct FAndroidToolchainInfo
{
	FString SDKPathSetting;
	bool bSDKPathSettingFound = false;
	FString NDKPathSetting;
	bool bNDKPathSettingFound = false;
	FString JavaPathSetting;
	bool bJavaPathSettingFound = false;
	FString SDKAPILevel;
	bool bSDKAPILevelFound = false;
	FString NDKAPILevel;
	bool bNDKAPILevelFound = false;
	FString SDKAPILevelOverride;
	bool bSDKAPILevelOverrideFound = false;
	FString NDKAPILevelOverride;
	bool bNDKAPILevelOverrideFound = false;

	FString AndroidHome;
	FString AndroidSdkRoot;
	FString NdkRoot;
	FString NdkRootAlias;
	FString JavaHome;

	FString EffectiveSDKPath;
	FString EffectiveNDKPath;
	FString EffectiveJavaPath;
	FString EffectiveSDKAPILevel;
	FString EffectiveNDKAPILevel;

	FString ExpectedPlatformPath;
	FString ExpectedBuildToolsPath;
	FString ExpectedCMakePath;
	FString ExpectedNdkSideBySidePath;
	FString EffectiveNdkToolchainPath;
	FString AdbPath;
	FString AdbPathFromPATH;
	FString SdkManagerPath;
	FString JavaExecutablePath;
	FString JavaReleasePath;
	FString JavaVersion;
	int32 JavaMajorVersion = 0;
	FString SetupAndroidScript;
	FString SuggestedManagedRoot;

	bool bExpectedPlatformInstalled = false;
	bool bExpectedBuildToolsInstalled = false;
	bool bExpectedCMakeInstalled = false;
	bool bExpectedNdkInstalledUnderSdk = false;
	bool bEffectiveNdkVersionMatches = false;
	bool bEffectiveNdkHasToolchain = false;
	bool bAdbExists = false;
	bool bSdkManagerExists = false;
	bool bJavaExecutableExists = false;
	bool bJavaReleaseExists = false;
	bool bJavaVersionSupported = false;
	bool bSetupAndroidScriptExists = false;
};

FAndroidToolchainInfo CollectAndroidToolchainInfo()
{
	FAndroidToolchainInfo Info;
	const FPICOAndroidRequirements& Requirements = GetAndroidRequirements();

	Info.bSDKPathSettingFound = PICOAndroidToolchainGetConfigStringValue(PICOAndroidToolchainSDKSettingsSection, TEXT("SDKPath"), GEngineIni, Info.SDKPathSetting);
	Info.bNDKPathSettingFound = PICOAndroidToolchainGetConfigStringValue(PICOAndroidToolchainSDKSettingsSection, TEXT("NDKPath"), GEngineIni, Info.NDKPathSetting);
	Info.bJavaPathSettingFound = PICOAndroidToolchainGetConfigStringValue(PICOAndroidToolchainSDKSettingsSection, TEXT("JavaPath"), GEngineIni, Info.JavaPathSetting);
	Info.bSDKAPILevelFound = PICOAndroidToolchainGetConfigStringValue(PICOAndroidToolchainSDKSettingsSection, TEXT("SDKAPILevel"), GEngineIni, Info.SDKAPILevel);
	Info.bNDKAPILevelFound = PICOAndroidToolchainGetConfigStringValue(PICOAndroidToolchainSDKSettingsSection, TEXT("NDKAPILevel"), GEngineIni, Info.NDKAPILevel);
	Info.bSDKAPILevelOverrideFound = PICOAndroidToolchainGetConfigStringValue(PICOAndroidToolchainRuntimeSettingsSection, TEXT("SDKAPILevelOverride"), GEngineIni, Info.SDKAPILevelOverride);
	Info.bNDKAPILevelOverrideFound = PICOAndroidToolchainGetConfigStringValue(PICOAndroidToolchainRuntimeSettingsSection, TEXT("NDKAPILevelOverride"), GEngineIni, Info.NDKAPILevelOverride);

	Info.SDKPathSetting = PICOAndroidToolchainTrimDirectoryPathConfigValue(Info.SDKPathSetting);
	Info.NDKPathSetting = PICOAndroidToolchainTrimDirectoryPathConfigValue(Info.NDKPathSetting);
	Info.JavaPathSetting = PICOAndroidToolchainTrimDirectoryPathConfigValue(Info.JavaPathSetting);
	Info.SDKAPILevel = Info.SDKAPILevel.TrimStartAndEnd();
	Info.NDKAPILevel = Info.NDKAPILevel.TrimStartAndEnd();
	Info.SDKAPILevelOverride = Info.SDKAPILevelOverride.TrimStartAndEnd();
	Info.NDKAPILevelOverride = Info.NDKAPILevelOverride.TrimStartAndEnd();

	Info.AndroidHome = GetEnvPath(TEXT("ANDROID_HOME"));
	Info.AndroidSdkRoot = GetEnvPath(TEXT("ANDROID_SDK_ROOT"));
	Info.NdkRoot = GetEnvPath(TEXT("NDKROOT"));
	Info.NdkRootAlias = GetEnvPath(TEXT("NDK_ROOT"));
	Info.JavaHome = GetEnvPath(TEXT("JAVA_HOME"));

	Info.EffectiveSDKPath = !Info.SDKPathSetting.IsEmpty() ? Info.SDKPathSetting : (!Info.AndroidHome.IsEmpty() ? Info.AndroidHome : Info.AndroidSdkRoot);
	Info.EffectiveNDKPath = !Info.NDKPathSetting.IsEmpty() ? Info.NDKPathSetting : (!Info.NdkRoot.IsEmpty() ? Info.NdkRoot : Info.NdkRootAlias);
	Info.EffectiveJavaPath = !Info.JavaPathSetting.IsEmpty() ? Info.JavaPathSetting : Info.JavaHome;
	Info.EffectiveSDKAPILevel = !Info.SDKAPILevelOverride.IsEmpty() ? Info.SDKAPILevelOverride : Info.SDKAPILevel;
	Info.EffectiveNDKAPILevel = !Info.NDKAPILevelOverride.IsEmpty() ? Info.NDKAPILevelOverride : Info.NDKAPILevel;

	Info.ExpectedPlatformPath = FPaths::Combine(Info.EffectiveSDKPath, TEXT("platforms"), Requirements.Platform);
	Info.ExpectedBuildToolsPath = FPaths::Combine(Info.EffectiveSDKPath, TEXT("build-tools"), Requirements.BuildTools);
	Info.ExpectedCMakePath = FPaths::Combine(Info.EffectiveSDKPath, TEXT("cmake"), Requirements.CMake);
	Info.ExpectedNdkSideBySidePath = FPaths::Combine(Info.EffectiveSDKPath, TEXT("ndk"), Requirements.Ndk);
	Info.EffectiveNdkToolchainPath = FPaths::Combine(Info.EffectiveNDKPath, TEXT("toolchains"), TEXT("llvm"));
	Info.AdbPath = GetAdbExecutablePath(Info.EffectiveSDKPath);
	Info.AdbPathFromPATH = FindExecutableOnPath(TEXT("adb"));
	Info.SdkManagerPath = GetSdkManagerPath(Info.EffectiveSDKPath);
	Info.JavaExecutablePath = GetJavaExecutablePath(Info.EffectiveJavaPath);
	Info.JavaReleasePath = FPaths::Combine(Info.EffectiveJavaPath, TEXT("release"));
	Info.SetupAndroidScript = Requirements.SetupScript;

	const FEngineVersion& EngineVersion = FEngineVersion::Current();
	Info.SuggestedManagedRoot = FString::Printf(TEXT("D:/UEAndroid/UE_%d.%d"), EngineVersion.GetMajor(), EngineVersion.GetMinor());

	Info.bExpectedPlatformInstalled = PICOAndroidToolchainDirectoryExists(Info.ExpectedPlatformPath);
	Info.bExpectedBuildToolsInstalled = PICOAndroidToolchainDirectoryExists(Info.ExpectedBuildToolsPath);
	Info.bExpectedCMakeInstalled = PICOAndroidToolchainDirectoryExists(Info.ExpectedCMakePath);
	Info.bExpectedNdkInstalledUnderSdk = PICOAndroidToolchainDirectoryExists(Info.ExpectedNdkSideBySidePath);
	Info.bEffectiveNdkVersionMatches = FPaths::GetCleanFilename(Info.EffectiveNDKPath).Equals(Requirements.Ndk, ESearchCase::IgnoreCase);
	Info.bEffectiveNdkHasToolchain = PICOAndroidToolchainDirectoryExists(Info.EffectiveNdkToolchainPath);
	Info.bAdbExists = PICOAndroidToolchainFileExists(Info.AdbPath) || PICOAndroidToolchainFileExists(Info.AdbPathFromPATH);
	Info.bSdkManagerExists = PICOAndroidToolchainFileExists(Info.SdkManagerPath);
	Info.bJavaExecutableExists = PICOAndroidToolchainFileExists(Info.JavaExecutablePath);
	Info.bJavaReleaseExists = PICOAndroidToolchainFileExists(Info.JavaReleasePath);
	Info.bJavaVersionSupported =
		Requirements.bLoadedJavaRequirement &&
		GetPICOJavaMajorVersion(Info.EffectiveJavaPath, Info.JavaMajorVersion, Info.JavaVersion) &&
		Info.JavaMajorVersion >= Requirements.MinimumJavaMajor;
	Info.bSetupAndroidScriptExists = PICOAndroidToolchainFileExists(Info.SetupAndroidScript);

	return Info;
}

void SetBoolStatus(TSharedRef<FJsonObject> Object, const TCHAR* FieldName, bool bValue)
{
	Object->SetBoolField(FieldName, bValue);
}

TSharedRef<FJsonObject> BuildAndroidEnvironmentReportObject()
{
	const FAndroidToolchainInfo Info = CollectAndroidToolchainInfo();
	const FPICOAndroidRequirements& Requirements = GetAndroidRequirements();
	const bool bSDKRootExists = PICOAndroidToolchainDirectoryExists(Info.EffectiveSDKPath);
	const bool bNDKRootExists = PICOAndroidToolchainDirectoryExists(Info.EffectiveNDKPath);
	const bool bJavaRootExists = PICOAndroidToolchainDirectoryExists(Info.EffectiveJavaPath);
	const bool bRequirementsLoaded =
		Requirements.bLoadedFromEngine &&
		Requirements.bLoadedJavaRequirement &&
		Requirements.bLoadedDefaultApiLevels;
	const bool bRequiredComponentsInstalled =
		bRequirementsLoaded &&
		Info.bExpectedPlatformInstalled &&
		Info.bExpectedBuildToolsInstalled &&
		Info.bExpectedCMakeInstalled &&
		(Info.bExpectedNdkInstalledUnderSdk || (Info.bEffectiveNdkVersionMatches && Info.bEffectiveNdkHasToolchain));
	const bool bReady = bSDKRootExists && bNDKRootExists && bJavaRootExists && Info.bJavaExecutableExists &&
		Info.bJavaReleaseExists && Info.bJavaVersionSupported && Info.bAdbExists && bRequiredComponentsInstalled;

	const TSharedRef<FJsonObject> Summary = MakeShared<FJsonObject>();
	Summary->SetStringField(TEXT("status"), bReady ? TEXT("ready") : TEXT("needsSetup"));
	Summary->SetBoolField(TEXT("sdkRootExists"), bSDKRootExists);
	Summary->SetBoolField(TEXT("ndkRootExists"), bNDKRootExists);
	Summary->SetBoolField(TEXT("javaRootExists"), bJavaRootExists);
	Summary->SetBoolField(TEXT("javaVersionSupported"), Info.bJavaVersionSupported);
	Summary->SetBoolField(TEXT("adbAvailable"), Info.bAdbExists);
	Summary->SetBoolField(TEXT("sdkManagerAvailable"), Info.bSdkManagerExists);
	Summary->SetBoolField(TEXT("requiredComponentsInstalled"), bRequiredComponentsInstalled);
	Summary->SetBoolField(TEXT("requirementsLoaded"), bRequirementsLoaded);

	const TSharedRef<FJsonObject> Expected = MakeShared<FJsonObject>();
	Expected->SetStringField(TEXT("platform"), Requirements.Platform);
	Expected->SetStringField(TEXT("buildTools"), Requirements.BuildTools);
	Expected->SetStringField(TEXT("cmake"), Requirements.CMake);
	Expected->SetStringField(TEXT("ndk"), Requirements.Ndk);
	Expected->SetStringField(TEXT("requirementsSource"), Requirements.SourceFile);
	Expected->SetBoolField(TEXT("loadedFromEngine"), Requirements.bLoadedFromEngine);
	Expected->SetBoolField(TEXT("loadedFromAndroidSdkJson"), Requirements.bLoadedFromAndroidSdkJson);
	Expected->SetStringField(TEXT("setupRequirementsSource"), Requirements.SetupScript);
	Expected->SetBoolField(TEXT("loadedFromSetupScript"), Requirements.bLoadedFromSetupScript);
	Expected->SetNumberField(TEXT("minimumJavaMajor"), Requirements.MinimumJavaMajor);
	Expected->SetStringField(TEXT("javaRequirementSource"), Requirements.JavaRequirementSource);
	Expected->SetBoolField(TEXT("loadedJavaRequirement"), Requirements.bLoadedJavaRequirement);
	Expected->SetStringField(TEXT("sdkApiLevel"), Requirements.DefaultSDKApiLevel);
	Expected->SetStringField(TEXT("ndkApiLevel"), Requirements.DefaultNdkApiLevel);
	Expected->SetStringField(TEXT("apiLevelRequirementsSource"), Requirements.BaseEngineConfig);
	Expected->SetBoolField(TEXT("loadedDefaultApiLevels"), Requirements.bLoadedDefaultApiLevels);
	Expected->SetStringField(TEXT("suggestedManagedRoot"), Info.SuggestedManagedRoot);

	const TSharedRef<FJsonObject> UnrealSettings = MakeShared<FJsonObject>();
	UnrealSettings->SetStringField(TEXT("PICOAndroidToolchainSDKSettingsSection"), PICOAndroidToolchainSDKSettingsSection);
	UnrealSettings->SetStringField(TEXT("PICOAndroidToolchainRuntimeSettingsSection"), PICOAndroidToolchainRuntimeSettingsSection);
	UnrealSettings->SetStringField(TEXT("engineIni"), GEngineIni);
	UnrealSettings->SetBoolField(TEXT("sdkPathSettingFound"), Info.bSDKPathSettingFound);
	UnrealSettings->SetStringField(TEXT("sdkPathSetting"), Info.SDKPathSetting);
	UnrealSettings->SetBoolField(TEXT("ndkPathSettingFound"), Info.bNDKPathSettingFound);
	UnrealSettings->SetStringField(TEXT("ndkPathSetting"), Info.NDKPathSetting);
	UnrealSettings->SetBoolField(TEXT("javaPathSettingFound"), Info.bJavaPathSettingFound);
	UnrealSettings->SetStringField(TEXT("javaPathSetting"), Info.JavaPathSetting);
	UnrealSettings->SetStringField(TEXT("effectiveSDKPath"), Info.EffectiveSDKPath);
	UnrealSettings->SetStringField(TEXT("effectiveNDKPath"), Info.EffectiveNDKPath);
	UnrealSettings->SetStringField(TEXT("effectiveJavaPath"), Info.EffectiveJavaPath);
	UnrealSettings->SetBoolField(TEXT("sdkApiLevelFound"), Info.bSDKAPILevelFound);
	UnrealSettings->SetStringField(TEXT("sdkApiLevel"), Info.SDKAPILevel);
	UnrealSettings->SetBoolField(TEXT("ndkApiLevelFound"), Info.bNDKAPILevelFound);
	UnrealSettings->SetStringField(TEXT("ndkApiLevel"), Info.NDKAPILevel);
	UnrealSettings->SetBoolField(TEXT("sdkApiLevelOverrideFound"), Info.bSDKAPILevelOverrideFound);
	UnrealSettings->SetStringField(TEXT("sdkApiLevelOverride"), Info.SDKAPILevelOverride);
	UnrealSettings->SetBoolField(TEXT("ndkApiLevelOverrideFound"), Info.bNDKAPILevelOverrideFound);
	UnrealSettings->SetStringField(TEXT("ndkApiLevelOverride"), Info.NDKAPILevelOverride);

	const TSharedRef<FJsonObject> Environment = MakeShared<FJsonObject>();
	Environment->SetStringField(TEXT("ANDROID_HOME"), Info.AndroidHome);
	Environment->SetStringField(TEXT("ANDROID_SDK_ROOT"), Info.AndroidSdkRoot);
	Environment->SetStringField(TEXT("NDKROOT"), Info.NdkRoot);
	Environment->SetStringField(TEXT("NDK_ROOT"), Info.NdkRootAlias);
	Environment->SetStringField(TEXT("JAVA_HOME"), Info.JavaHome);
	Environment->SetStringField(TEXT("adbFromPATH"), Info.AdbPathFromPATH);

	const TSharedRef<FJsonObject> Components = MakeShared<FJsonObject>();
	Components->SetStringField(TEXT("expectedPlatformPath"), Info.ExpectedPlatformPath);
	Components->SetBoolField(TEXT("expectedPlatformInstalled"), Info.bExpectedPlatformInstalled);
	Components->SetStringField(TEXT("expectedBuildToolsPath"), Info.ExpectedBuildToolsPath);
	Components->SetBoolField(TEXT("expectedBuildToolsInstalled"), Info.bExpectedBuildToolsInstalled);
	Components->SetStringField(TEXT("expectedCMakePath"), Info.ExpectedCMakePath);
	Components->SetBoolField(TEXT("expectedCMakeInstalled"), Info.bExpectedCMakeInstalled);
	Components->SetStringField(TEXT("expectedNdkSideBySidePath"), Info.ExpectedNdkSideBySidePath);
	Components->SetBoolField(TEXT("expectedNdkInstalledUnderSdk"), Info.bExpectedNdkInstalledUnderSdk);
	Components->SetStringField(TEXT("effectiveNdkToolchainPath"), Info.EffectiveNdkToolchainPath);
	Components->SetBoolField(TEXT("effectiveNdkVersionMatches"), Info.bEffectiveNdkVersionMatches);
	Components->SetBoolField(TEXT("effectiveNdkHasToolchain"), Info.bEffectiveNdkHasToolchain);

	const TSharedRef<FJsonObject> Executables = MakeShared<FJsonObject>();
	Executables->SetObjectField(TEXT("adb"), ProbeExecutable(TEXT("adb"), PICOAndroidToolchainFileExists(Info.AdbPath) ? Info.AdbPath : Info.AdbPathFromPATH, TEXT("version")));
	Executables->SetObjectField(TEXT("java"), ProbeExecutable(TEXT("java"), Info.JavaExecutablePath, TEXT("-version")));
	Executables->SetStringField(TEXT("javaReleaseFile"), Info.JavaReleasePath);
	Executables->SetBoolField(TEXT("javaReleaseFileExists"), Info.bJavaReleaseExists);
	Executables->SetStringField(TEXT("javaVersion"), Info.JavaVersion);
	Executables->SetNumberField(TEXT("javaMajorVersion"), Info.JavaMajorVersion);
	Executables->SetBoolField(TEXT("javaVersionSupported"), Info.bJavaVersionSupported);
	Executables->SetObjectField(TEXT("sdkmanager"), ProbeExecutable(TEXT("sdkmanager"), Info.SdkManagerPath, TEXT("--version")));
	Executables->SetStringField(TEXT("setupAndroidScript"), Info.SetupAndroidScript);
	Executables->SetBoolField(TEXT("setupAndroidScriptExists"), Info.bSetupAndroidScriptExists);

	TArray<TSharedPtr<FJsonValue>> AndroidStudioCandidates;
#if PLATFORM_WINDOWS
	const FString ProgramFiles = FPlatformMisc::GetEnvironmentVariable(TEXT("ProgramFiles"));
	const FString ProgramFilesX86 = FPlatformMisc::GetEnvironmentVariable(TEXT("ProgramFiles(x86)"));
	const FString LocalAppData = FPlatformMisc::GetEnvironmentVariable(TEXT("LOCALAPPDATA"));
	const FString Candidates[] = {
		FPaths::Combine(ProgramFiles, TEXT("Android"), TEXT("Android Studio")),
		FPaths::Combine(ProgramFilesX86, TEXT("Android"), TEXT("Android Studio")),
		FPaths::Combine(LocalAppData, TEXT("Programs"), TEXT("Android Studio"))
	};
	for (const FString& Candidate : Candidates)
	{
		const TSharedRef<FJsonObject> CandidateJson = MakeShared<FJsonObject>();
		CandidateJson->SetStringField(TEXT("path"), Candidate);
		CandidateJson->SetBoolField(TEXT("exists"), PICOAndroidToolchainDirectoryExists(Candidate));
		CandidateJson->SetStringField(TEXT("bundledJbr"), FPaths::Combine(Candidate, TEXT("jbr")));
		CandidateJson->SetBoolField(TEXT("bundledJbrExists"), PICOAndroidToolchainDirectoryExists(FPaths::Combine(Candidate, TEXT("jbr"))));
		AndroidStudioCandidates.Add(MakeShared<FJsonValueObject>(CandidateJson));
	}
#endif

	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetNumberField(TEXT("schemaVersion"), 1);
	Result->SetStringField(TEXT("toolset"), TEXT("PICOUnrealMCP.PICOOpenXRAndroidToolchainToolset"));
	Result->SetStringField(TEXT("tool"), TEXT("GetAndroidEnvironmentReport"));
	Result->SetObjectField(TEXT("summary"), Summary);
	Result->SetObjectField(TEXT("expected"), Expected);
	Result->SetObjectField(TEXT("unrealSettings"), UnrealSettings);
	Result->SetObjectField(TEXT("environment"), Environment);
	Result->SetObjectField(TEXT("components"), Components);
	Result->SetObjectField(TEXT("executables"), Executables);
	Result->SetArrayField(TEXT("androidStudioCandidates"), AndroidStudioCandidates);
	return Result;
}

void AddFixAction(
	TArray<TSharedPtr<FJsonValue>>& Actions,
	const FString& Id,
	const FString& Severity,
	const FString& FixKind,
	bool bAutoExecutable,
	const FString& Action,
	const FString& Details)
{
	const TSharedRef<FJsonObject> ActionJson = MakeShared<FJsonObject>();
	ActionJson->SetStringField(TEXT("id"), Id);
	ActionJson->SetStringField(TEXT("severity"), Severity);
	ActionJson->SetStringField(TEXT("fixKind"), FixKind);
	ActionJson->SetBoolField(TEXT("autoExecutable"), bAutoExecutable);
	ActionJson->SetStringField(TEXT("action"), Action);
	ActionJson->SetStringField(TEXT("details"), Details);
	Actions.Add(MakeShared<FJsonValueObject>(ActionJson));
}

void AddPathSettingChange(
	TArray<TSharedPtr<FJsonValue>>& Changes,
	const TCHAR* Key,
	const FString& NewValue,
	bool bDryRun,
	bool& bOutChanged,
	bool& bOutWriteFailed)
{
	FString CurrentValue;
	const bool bFound = PICOAndroidToolchainGetConfigStringValue(PICOAndroidToolchainSDKSettingsSection, Key, GEngineIni, CurrentValue);
	const FString CurrentPath = PICOAndroidToolchainTrimDirectoryPathConfigValue(CurrentValue);
	const FString NewPath = PICOAndroidToolchainTrimPathValue(NewValue);
	const bool bChanged = CurrentPath.IsEmpty() || !CurrentPath.Equals(NewPath, ESearchCase::IgnoreCase);

	const TSharedRef<FJsonObject> Change = MakeShared<FJsonObject>();
	Change->SetStringField(TEXT("configIni"), TEXT("GEngineIni"));
	Change->SetStringField(TEXT("configFile"), GEngineIni);
	Change->SetStringField(TEXT("configSection"), PICOAndroidToolchainSDKSettingsSection);
	Change->SetStringField(TEXT("configKey"), Key);
	Change->SetBoolField(TEXT("previousValueFound"), bFound);
	Change->SetStringField(TEXT("previousValue"), CurrentPath);
	Change->SetStringField(TEXT("expectedValue"), NewPath);
	Change->SetBoolField(TEXT("changed"), bChanged);
	Change->SetBoolField(TEXT("written"), false);

	if (bChanged)
	{
		bOutChanged = true;
	}

	if (bChanged && !bDryRun)
	{
		if (GConfig)
		{
			GConfig->SetString(PICOAndroidToolchainSDKSettingsSection, Key, *FormatDirectoryPathConfigValue(NewPath), GEngineIni);
			Change->SetBoolField(TEXT("written"), true);
		}
		else
		{
			bOutWriteFailed = true;
			Change->SetStringField(TEXT("error"), TEXT("GConfig is not available."));
		}
	}

	Changes.Add(MakeShared<FJsonValueObject>(Change));
}

void AddStringSettingChange(
	TArray<TSharedPtr<FJsonValue>>& Changes,
	const TCHAR* Key,
	const FString& NewValue,
	bool bDryRun,
	bool& bOutChanged,
	bool& bOutWriteFailed)
{
	FString CurrentValue;
	const bool bFound = PICOAndroidToolchainGetConfigStringValue(PICOAndroidToolchainSDKSettingsSection, Key, GEngineIni, CurrentValue);
	const bool bChanged = CurrentValue.TrimStartAndEnd() != NewValue;

	const TSharedRef<FJsonObject> Change = MakeShared<FJsonObject>();
	Change->SetStringField(TEXT("configIni"), TEXT("GEngineIni"));
	Change->SetStringField(TEXT("configFile"), GEngineIni);
	Change->SetStringField(TEXT("configSection"), PICOAndroidToolchainSDKSettingsSection);
	Change->SetStringField(TEXT("configKey"), Key);
	Change->SetBoolField(TEXT("previousValueFound"), bFound);
	Change->SetStringField(TEXT("previousValue"), CurrentValue);
	Change->SetStringField(TEXT("expectedValue"), NewValue);
	Change->SetBoolField(TEXT("changed"), bChanged);
	Change->SetBoolField(TEXT("written"), false);

	if (bChanged)
	{
		bOutChanged = true;
	}

	if (bChanged && !bDryRun)
	{
		if (GConfig)
		{
			GConfig->SetString(PICOAndroidToolchainSDKSettingsSection, Key, *NewValue, GEngineIni);
			Change->SetBoolField(TEXT("written"), true);
		}
		else
		{
			bOutWriteFailed = true;
			Change->SetStringField(TEXT("error"), TEXT("GConfig is not available."));
		}
	}

	Changes.Add(MakeShared<FJsonValueObject>(Change));
}
} // namespace

FString UPICOOpenXRAndroidToolchainToolset::GetAndroidEnvironmentReport()
{
	return PICOAndroidToolchainJsonToString(BuildAndroidEnvironmentReportObject());
}

FString UPICOOpenXRAndroidToolchainToolset::GetAndroidToolchainFixPlan()
{
	const FAndroidToolchainInfo Info = CollectAndroidToolchainInfo();
	const FPICOAndroidRequirements& Requirements = GetAndroidRequirements();
	TArray<TSharedPtr<FJsonValue>> Actions;

	if (!PICOAndroidToolchainDirectoryExists(Info.EffectiveSDKPath))
	{
		AddFixAction(
			Actions,
			TEXT("android.sdk_root.missing"),
			TEXT("error"),
			TEXT("externalInstall"),
			false,
			TEXT("Install or create an Android SDK root for the current Unreal Engine, then bind Unreal to that path."),
			FString::Printf(TEXT("Recommended managed root: %s. Run %s or install cmdline-tools plus platform %s, build-tools %s, CMake %s, and NDK %s into that SDK root."), *Info.SuggestedManagedRoot, *Requirements.SetupScript, *Requirements.Platform, *Requirements.BuildTools, *Requirements.CMake, *Requirements.Ndk));
	}

	if (!Info.bSdkManagerExists)
	{
		AddFixAction(
			Actions,
			TEXT("android.sdkmanager.missing"),
			TEXT("error"),
			TEXT("externalInstall"),
			false,
			TEXT("Install Android command-line tools or Android Studio so sdkmanager is available."),
			TEXT("A fresh developer machine usually needs Android Studio or cmdline-tools before SetupAndroid can install SDK packages."));
	}

	if (!Info.bAdbExists)
	{
		AddFixAction(
			Actions,
			TEXT("android.adb.missing"),
			TEXT("error"),
			TEXT("externalInstall"),
			false,
			TEXT("Install Android platform-tools so adb is available."),
			TEXT("adb should exist under <SDK>/platform-tools/adb.exe. It is required for device discovery, install, launch, and log collection."));
	}

	if (!Info.bJavaExecutableExists || !Info.bJavaReleaseExists || !Info.bJavaVersionSupported)
	{
		AddFixAction(
			Actions,
			TEXT("android.java.missing"),
			TEXT("error"),
			TEXT("externalInstall"),
			false,
			TEXT("Install Android Studio JBR or a compatible JDK and bind Unreal's JavaPath to it."),
			FString::Printf(TEXT("The current engine requires a JDK root with a release file declaring Java %d or newer. Prefer the JBR bundled with Android Studio or the Java path created by this engine's Android setup workflow."), Requirements.MinimumJavaMajor));
	}

	if (!Info.bExpectedPlatformInstalled || !Info.bExpectedBuildToolsInstalled || !Info.bExpectedCMakeInstalled ||
		!(Info.bExpectedNdkInstalledUnderSdk || (Info.bEffectiveNdkVersionMatches && Info.bEffectiveNdkHasToolchain)))
	{
		AddFixAction(
			Actions,
			TEXT("android.engine_components.missing"),
			TEXT("error"),
			TEXT("externalInstall"),
			false,
			TEXT("Install the exact Android SDK components expected by the current Unreal Engine."),
			FString::Printf(TEXT("Required components: platforms;%s, build-tools;%s, cmake;%s, ndk;%s. Use %s when possible."), *Requirements.Platform, *Requirements.BuildTools, *Requirements.CMake, *Requirements.Ndk, *Requirements.SetupScript));
	}

	if (Info.SDKPathSetting.IsEmpty() || Info.NDKPathSetting.IsEmpty() || Info.JavaPathSetting.IsEmpty())
	{
		AddFixAction(
			Actions,
			TEXT("unreal.android_sdk_settings.unbound"),
			TEXT("warning"),
			TEXT("config"),
			true,
			TEXT("Bind Unreal Android SDK settings to the validated SDK, NDK, and Java paths."),
			TEXT("After a known-good SDK/NDK/JDK exists, call ApplyUnrealAndroidSdkSettings with bDryRun=true first, then bDryRun=false after approval."));
	}

	const TSharedRef<FJsonObject> Summary = MakeShared<FJsonObject>();
	Summary->SetStringField(TEXT("status"), Actions.Num() == 0 ? TEXT("ready") : TEXT("needsSetup"));
	Summary->SetNumberField(TEXT("actionCount"), Actions.Num());
	Summary->SetStringField(TEXT("suggestedManagedRoot"), Info.SuggestedManagedRoot);

	TArray<TSharedPtr<FJsonValue>> RecommendedOrder;
	RecommendedOrder.Add(MakeShared<FJsonValueString>(TEXT("Install Android Studio or Android command-line tools when sdkmanager/java are missing.")));
	RecommendedOrder.Add(MakeShared<FJsonValueString>(TEXT("Run the current engine's Android setup script or install the exact components declared by the current engine.")));
	RecommendedOrder.Add(MakeShared<FJsonValueString>(TEXT("Bind Unreal Android SDK settings to the validated SDK, NDK, and Java roots.")));
	RecommendedOrder.Add(MakeShared<FJsonValueString>(TEXT("Run GetAndroidEnvironmentReport again, then GetProjectHealthCheck.")));

	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetNumberField(TEXT("schemaVersion"), 1);
	Result->SetStringField(TEXT("toolset"), TEXT("PICOUnrealMCP.PICOOpenXRAndroidToolchainToolset"));
	Result->SetStringField(TEXT("tool"), TEXT("GetAndroidToolchainFixPlan"));
	Result->SetBoolField(TEXT("containsWriteOperations"), false);
	Result->SetObjectField(TEXT("summary"), Summary);
	Result->SetArrayField(TEXT("actions"), Actions);
	Result->SetArrayField(TEXT("recommendedOrder"), RecommendedOrder);
	return PICOAndroidToolchainJsonToString(Result);
}

FString UPICOOpenXRAndroidToolchainToolset::ApplyUnrealAndroidSdkSettings(const FString& SDKPath, const FString& NDKPath, const FString& JavaPath, bool bDryRun)
{
	const FPICOAndroidRequirements& Requirements = GetAndroidRequirements();
	const FString NormalizedSDKPath = PICOAndroidToolchainTrimPathValue(SDKPath);
	const FString NormalizedNDKPath = PICOAndroidToolchainTrimPathValue(NDKPath);
	const FString NormalizedJavaPath = PICOAndroidToolchainTrimPathValue(JavaPath);

	const FString AdbPath = GetAdbExecutablePath(NormalizedSDKPath);
	const FString JavaExecutablePath = GetJavaExecutablePath(NormalizedJavaPath);
	const FString ExpectedPlatformPath = FPaths::Combine(NormalizedSDKPath, TEXT("platforms"), Requirements.Platform);
	const FString ExpectedBuildToolsPath = FPaths::Combine(NormalizedSDKPath, TEXT("build-tools"), Requirements.BuildTools);
	const FString ExpectedCMakePath = FPaths::Combine(NormalizedSDKPath, TEXT("cmake"), Requirements.CMake);
	const FString ExpectedNdkPath = FPaths::Combine(NormalizedSDKPath, TEXT("ndk"), Requirements.Ndk);
	const FString NdkToolchainPath = FPaths::Combine(NormalizedNDKPath, TEXT("toolchains"), TEXT("llvm"));
	const bool bSDKPathExists = PICOAndroidToolchainDirectoryExists(NormalizedSDKPath);
	const bool bNDKPathExists = PICOAndroidToolchainDirectoryExists(NormalizedNDKPath);
	const bool bJavaPathExists = PICOAndroidToolchainDirectoryExists(NormalizedJavaPath);
	const bool bAdbExists = PICOAndroidToolchainFileExists(AdbPath);
	const bool bJavaExecutableExists = PICOAndroidToolchainFileExists(JavaExecutablePath);
	const FString JavaReleasePath = FPaths::Combine(NormalizedJavaPath, TEXT("release"));
	const bool bJavaReleaseExists = PICOAndroidToolchainFileExists(JavaReleasePath);
	int32 JavaMajorVersion = 0;
	FString JavaVersion;
	const bool bJavaVersionSupported =
		Requirements.bLoadedJavaRequirement &&
		GetPICOJavaMajorVersion(NormalizedJavaPath, JavaMajorVersion, JavaVersion) &&
		JavaMajorVersion >= Requirements.MinimumJavaMajor;
	const bool bExpectedPlatformInstalled = PICOAndroidToolchainDirectoryExists(ExpectedPlatformPath);
	const bool bExpectedBuildToolsInstalled = PICOAndroidToolchainDirectoryExists(ExpectedBuildToolsPath);
	const bool bExpectedCMakeInstalled = PICOAndroidToolchainDirectoryExists(ExpectedCMakePath);
	const bool bExpectedNdkInstalled = PICOAndroidToolchainDirectoryExists(ExpectedNdkPath);
	const bool bNdkVersionMatches = FPaths::GetCleanFilename(NormalizedNDKPath).Equals(Requirements.Ndk, ESearchCase::IgnoreCase);
	const bool bNdkToolchainExists = PICOAndroidToolchainDirectoryExists(NdkToolchainPath);
	const bool bInputsValid =
		Requirements.bLoadedFromEngine &&
		Requirements.bLoadedJavaRequirement &&
		Requirements.bLoadedDefaultApiLevels &&
		bSDKPathExists &&
		bNDKPathExists &&
		bJavaPathExists &&
		bAdbExists &&
		bJavaExecutableExists &&
		bJavaReleaseExists &&
		bJavaVersionSupported &&
		bExpectedPlatformInstalled &&
		bExpectedBuildToolsInstalled &&
		bExpectedCMakeInstalled &&
		(bExpectedNdkInstalled || (bNdkVersionMatches && bNdkToolchainExists));
	const bool bValidationFailed = !bDryRun && !bInputsValid;

	const TSharedRef<FJsonObject> Validation = MakeShared<FJsonObject>();
	Validation->SetBoolField(TEXT("validForApply"), bInputsValid);
	Validation->SetBoolField(TEXT("sdkPathExists"), bSDKPathExists);
	Validation->SetBoolField(TEXT("ndkPathExists"), bNDKPathExists);
	Validation->SetBoolField(TEXT("javaPathExists"), bJavaPathExists);
	Validation->SetStringField(TEXT("adbPath"), AdbPath);
	Validation->SetBoolField(TEXT("adbExists"), bAdbExists);
	Validation->SetStringField(TEXT("javaExecutable"), JavaExecutablePath);
	Validation->SetBoolField(TEXT("javaExecutableExists"), bJavaExecutableExists);
	Validation->SetStringField(TEXT("javaReleaseFile"), JavaReleasePath);
	Validation->SetBoolField(TEXT("javaReleaseFileExists"), bJavaReleaseExists);
	Validation->SetStringField(TEXT("javaVersion"), JavaVersion);
	Validation->SetNumberField(TEXT("javaMajorVersion"), JavaMajorVersion);
	Validation->SetBoolField(TEXT("javaVersionSupported"), bJavaVersionSupported);
	Validation->SetNumberField(TEXT("minimumJavaMajor"), Requirements.MinimumJavaMajor);
	Validation->SetBoolField(TEXT("javaRequirementLoaded"), Requirements.bLoadedJavaRequirement);
	Validation->SetStringField(TEXT("expectedPlatformPath"), ExpectedPlatformPath);
	Validation->SetBoolField(TEXT("expectedPlatformInstalled"), bExpectedPlatformInstalled);
	Validation->SetStringField(TEXT("expectedBuildToolsPath"), ExpectedBuildToolsPath);
	Validation->SetBoolField(TEXT("expectedBuildToolsInstalled"), bExpectedBuildToolsInstalled);
	Validation->SetStringField(TEXT("expectedCMakePath"), ExpectedCMakePath);
	Validation->SetBoolField(TEXT("expectedCMakeInstalled"), bExpectedCMakeInstalled);
	Validation->SetStringField(TEXT("expectedNdkPath"), ExpectedNdkPath);
	Validation->SetBoolField(TEXT("expectedNdkInstalled"), bExpectedNdkInstalled);
	Validation->SetStringField(TEXT("ndkToolchainPath"), NdkToolchainPath);
	Validation->SetBoolField(TEXT("ndkVersionMatches"), bNdkVersionMatches);
	Validation->SetBoolField(TEXT("ndkToolchainExists"), bNdkToolchainExists);
	if (bValidationFailed)
	{
		Validation->SetStringField(TEXT("error"), TEXT("Refusing to write Android SDK settings because one or more requirements declared by the current engine could not be resolved or validated."));
	}

	TArray<TSharedPtr<FJsonValue>> Changes;
	bool bHasChanges = false;
	bool bWriteFailed = false;
	const bool bEffectiveDryRun = bDryRun || bValidationFailed;

	AddPathSettingChange(Changes, TEXT("SDKPath"), NormalizedSDKPath, bEffectiveDryRun, bHasChanges, bWriteFailed);
	AddPathSettingChange(Changes, TEXT("NDKPath"), NormalizedNDKPath, bEffectiveDryRun, bHasChanges, bWriteFailed);
	AddPathSettingChange(Changes, TEXT("JavaPath"), NormalizedJavaPath, bEffectiveDryRun, bHasChanges, bWriteFailed);
	AddStringSettingChange(Changes, TEXT("SDKAPILevel"), Requirements.DefaultSDKApiLevel, bEffectiveDryRun, bHasChanges, bWriteFailed);
	AddStringSettingChange(Changes, TEXT("NDKAPILevel"), Requirements.DefaultNdkApiLevel, bEffectiveDryRun, bHasChanges, bWriteFailed);

	if (!bEffectiveDryRun && GConfig)
	{
		GConfig->Flush(false, GEngineIni);
	}

	const bool bRequiresEditorRestart = !bDryRun && bHasChanges && !bValidationFailed && !bWriteFailed;

	const TSharedRef<FJsonObject> Summary = MakeShared<FJsonObject>();
	Summary->SetBoolField(TEXT("dryRun"), bDryRun);
	Summary->SetBoolField(TEXT("hasChanges"), bHasChanges);
	Summary->SetBoolField(TEXT("validationFailed"), bValidationFailed);
	Summary->SetBoolField(TEXT("writeFailed"), bWriteFailed || bValidationFailed);
	Summary->SetNumberField(TEXT("changeCount"), Changes.Num());
	SetAndroidToolchainRestartAndMCPReconnectFields(Summary, bRequiresEditorRestart);

	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetNumberField(TEXT("schemaVersion"), 1);
	Result->SetStringField(TEXT("toolset"), TEXT("PICOUnrealMCP.PICOOpenXRAndroidToolchainToolset"));
	Result->SetStringField(TEXT("tool"), TEXT("ApplyUnrealAndroidSdkSettings"));
	Result->SetStringField(TEXT("status"), (bWriteFailed || bValidationFailed) ? TEXT("error") : (bDryRun ? TEXT("dryRun") : TEXT("applied")));
	Result->SetBoolField(TEXT("containsWriteOperations"), !bEffectiveDryRun);
	SetAndroidToolchainRestartAndMCPReconnectFields(Result, bRequiresEditorRestart);
	Result->SetStringField(TEXT("postApplyNote"), TEXT("Restart the editor or reload Android platform settings before relying on packaging/device tools that may have cached the previous SDK paths."));
	Result->SetStringField(TEXT("verificationTool"), TEXT("PICOUnrealMCP.PICOOpenXRAndroidToolchainToolset.GetAndroidEnvironmentReport"));
	Result->SetObjectField(TEXT("summary"), Summary);
	Result->SetObjectField(TEXT("validation"), Validation);
	Result->SetArrayField(TEXT("changes"), Changes);
	return PICOAndroidToolchainJsonToString(Result);
}
