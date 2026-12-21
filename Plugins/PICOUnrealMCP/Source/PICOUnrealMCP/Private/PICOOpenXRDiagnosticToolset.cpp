// Copyright 2024 PICO Inc. All Rights Reserved.

#include "PICOOpenXRDiagnosticToolset.h"
#include "PICOUnrealMCPPlatformRequirements.h"

#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
FString JsonToString(const TSharedRef<FJsonObject>& Object)
{
	FString Result;
	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Result);
	FJsonSerializer::Serialize(Object, Writer);
	return Result;
}

FString PluginTypeToString(EPluginType PluginType)
{
	switch (PluginType)
	{
	case EPluginType::Engine:
		return TEXT("Engine");
	case EPluginType::Enterprise:
		return TEXT("Enterprise");
	case EPluginType::Project:
		return TEXT("Project");
	case EPluginType::External:
		return TEXT("External");
	case EPluginType::Mod:
		return TEXT("Mod");
	default:
		return TEXT("Unknown");
	}
}

TSharedRef<FJsonObject> PluginToJson(const FString& PluginName)
{
	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetStringField(TEXT("name"), PluginName);

	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(PluginName);
	Result->SetBoolField(TEXT("found"), Plugin.IsValid());

	if (Plugin.IsValid())
	{
		Result->SetBoolField(TEXT("enabled"), Plugin->IsEnabled());
		Result->SetStringField(TEXT("type"), PluginTypeToString(Plugin->GetType()));
		Result->SetStringField(TEXT("versionName"), Plugin->GetDescriptor().VersionName);
		Result->SetNumberField(TEXT("version"), Plugin->GetDescriptor().Version);
		Result->SetStringField(TEXT("engineVersion"), Plugin->GetDescriptor().EngineVersion);
		Result->SetStringField(TEXT("baseDir"), Plugin->GetBaseDir());
		Result->SetStringField(TEXT("descriptorFile"), Plugin->GetDescriptorFileName());
		Result->SetStringField(TEXT("mountedAssetPath"), Plugin->GetMountedAssetPath());
	}

	return Result;
}

TSharedRef<FJsonObject> CVarToJson(const TCHAR* CVarName)
{
	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetStringField(TEXT("name"), CVarName);

	IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(CVarName);
	Result->SetBoolField(TEXT("exists"), CVar != nullptr);

	if (CVar)
	{
		Result->SetStringField(TEXT("value"), CVar->GetString());
		Result->SetStringField(TEXT("help"), CVar->GetHelp());
	}

	return Result;
}

void AddConfigString(TSharedRef<FJsonObject> Object, const TCHAR* FieldName, const TCHAR* Section, const TCHAR* Key, const FString& IniFile)
{
	FString Value;
	const bool bFound = GConfig && GConfig->GetString(Section, Key, Value, IniFile);
	Object->SetBoolField(FString::Printf(TEXT("%sFound"), FieldName), bFound);
	Object->SetStringField(FieldName, bFound ? Value : FString());
}

void AddConfigBool(TSharedRef<FJsonObject> Object, const TCHAR* FieldName, const TCHAR* Section, const TCHAR* Key, const FString& IniFile)
{
	bool bValue = false;
	const bool bFound = GConfig && GConfig->GetBool(Section, Key, bValue, IniFile);
	Object->SetBoolField(FString::Printf(TEXT("%sFound"), FieldName), bFound);
	Object->SetBoolField(FieldName, bFound && bValue);
}

TSharedPtr<IPlugin> FindPlugin(const FString& PluginName)
{
	return IPluginManager::Get().FindPlugin(PluginName);
}

bool IsPluginEnabled(const FString& PluginName)
{
	const TSharedPtr<IPlugin> Plugin = FindPlugin(PluginName);
	return Plugin.IsValid() && Plugin->IsEnabled();
}

bool GetConfigStringValue(const TCHAR* Section, const TCHAR* Key, const FString& IniFile, FString& OutValue);
bool GetConfigBoolValue(const TCHAR* Section, const TCHAR* Key, const FString& IniFile, bool& bOutValue);
bool GetConfigIntValue(const TCHAR* Section, const TCHAR* Key, const FString& IniFile, int32& OutValue);

struct FProjectCodeInfo
{
	TArray<FString> TargetFiles;
	TArray<FString> BuildFiles;
	TArray<FString> CppFiles;
	TArray<FString> HeaderFiles;
	bool bProjectDescriptorHasModules = false;

	bool IsCPlusPlusProject() const
	{
		return bProjectDescriptorHasModules || TargetFiles.Num() > 0 || BuildFiles.Num() > 0 || CppFiles.Num() > 0 || HeaderFiles.Num() > 0;
	}
};

FProjectCodeInfo GetProjectCodeInfo()
{
	FProjectCodeInfo Result;
	const FString ProjectSourceDir = FPaths::Combine(FPaths::ProjectDir(), TEXT("Source"));

	IFileManager::Get().FindFilesRecursive(Result.TargetFiles, *ProjectSourceDir, TEXT("*.Target.cs"), true, false);
	IFileManager::Get().FindFilesRecursive(Result.BuildFiles, *ProjectSourceDir, TEXT("*.Build.cs"), true, false);
	IFileManager::Get().FindFilesRecursive(Result.CppFiles, *ProjectSourceDir, TEXT("*.cpp"), true, false);
	IFileManager::Get().FindFilesRecursive(Result.HeaderFiles, *ProjectSourceDir, TEXT("*.h"), true, false);

	FString ProjectDescriptorText;
	if (FFileHelper::LoadFileToString(ProjectDescriptorText, *FPaths::GetProjectFilePath()))
	{
		Result.bProjectDescriptorHasModules = ProjectDescriptorText.Contains(TEXT("\"Modules\""));
	}

	return Result;
}

bool IsCPlusPlusProject()
{
	return GetProjectCodeInfo().IsCPlusPlusProject();
}

FString TrimPathValue(const FString& InValue)
{
	FString Result = InValue.TrimStartAndEnd();
	Result.RemoveFromStart(TEXT("\""));
	Result.RemoveFromEnd(TEXT("\""));
	FPaths::NormalizeFilename(Result);
	FPaths::RemoveDuplicateSlashes(Result);
	Result.RemoveFromEnd(TEXT("/"));
	return Result;
}

FString TrimDirectoryPathConfigValue(const FString& InValue)
{
	FString Result = InValue.TrimStartAndEnd();
	const int32 PathKeyIndex = Result.Find(TEXT("Path="), ESearchCase::IgnoreCase);
	if (PathKeyIndex != INDEX_NONE)
	{
		Result = Result.Mid(PathKeyIndex + UE_ARRAY_COUNT(TEXT("Path=")) - 1);
		Result.RemoveFromEnd(TEXT(")"));
	}

	return TrimPathValue(Result);
}

bool AreNormalizedPathsEqual(const FString& Left, const FString& Right)
{
	const FString NormalizedLeft = TrimPathValue(Left);
	const FString NormalizedRight = TrimPathValue(Right);
	return !NormalizedLeft.IsEmpty() && !NormalizedRight.IsEmpty() && NormalizedLeft.Equals(NormalizedRight, ESearchCase::IgnoreCase);
}

bool ParseAndroidApiLevel(const FString& ApiLevel, int32& OutApiLevel)
{
	OutApiLevel = 0;
	FString TrimmedApiLevel = ApiLevel.TrimStartAndEnd();
	TrimmedApiLevel.RemoveFromStart(TEXT("android-"));
	return LexTryParseString(OutApiLevel, *TrimmedApiLevel);
}

TSharedPtr<FJsonValue> MakeStringJsonValue(const FString& Value)
{
	return MakeShared<FJsonValueString>(Value);
}

TSharedPtr<FJsonValue> MakeCapabilityPromptValue(const FString& Prompt, const FString& Route)
{
	const TSharedRef<FJsonObject> PromptJson = MakeShared<FJsonObject>();
	PromptJson->SetStringField(TEXT("prompt"), Prompt);
	PromptJson->SetStringField(TEXT("route"), Route);
	return MakeShared<FJsonValueObject>(PromptJson);
}

TSharedPtr<FJsonValue> MakeCapabilityToolValue(
	const FString& Toolset,
	const FString& Tool,
	const FString& Purpose,
	bool bWritesProjectConfig,
	const FString& WhenToUse)
{
	const TSharedRef<FJsonObject> ToolJson = MakeShared<FJsonObject>();
	ToolJson->SetStringField(TEXT("toolset"), Toolset);
	ToolJson->SetStringField(TEXT("tool"), Tool);
	ToolJson->SetStringField(TEXT("purpose"), Purpose);
	ToolJson->SetBoolField(TEXT("writesProjectConfig"), bWritesProjectConfig);
	ToolJson->SetStringField(TEXT("whenToUse"), WhenToUse);
	return MakeShared<FJsonValueObject>(ToolJson);
}

FString GetBestSupportedMsvcVersion(const FString& VisualStudioInstallDir, const FPICOWindowsCompilerRequirements& Requirements)
{
	const FString MsvcToolsDir = FPaths::Combine(VisualStudioInstallDir, TEXT("VC"), TEXT("Tools"), TEXT("MSVC"));
	TArray<FString> VersionDirs;
	IFileManager::Get().FindFiles(VersionDirs, *FPaths::Combine(MsvcToolsDir, TEXT("*")), false, true);

	FString BestVersion;
	for (const FString& VersionDir : VersionDirs)
	{
#if PLATFORM_WINDOWS
		const FString CompilerPath = FPaths::Combine(MsvcToolsDir, VersionDir, TEXT("bin"), TEXT("Hostx64"), TEXT("x64"), TEXT("cl.exe"));
		if (!IFileManager::Get().FileExists(*CompilerPath))
		{
			continue;
		}

		const uint64 FileVersion = FPlatformMisc::GetFileVersion(CompilerPath);
		TArray<FString> DirectoryVersionParts;
		VersionDir.ParseIntoArray(DirectoryVersionParts, TEXT("."), true);
		if (FileVersion == 0 || DirectoryVersionParts.IsEmpty())
		{
			continue;
		}
		const uint32 CompilerMinor = static_cast<uint32>((FileVersion >> 32) & 0xffff);
		const uint32 CompilerBuild = static_cast<uint32>((FileVersion >> 16) & 0xffff);
		const FString CompilerVersion = FString::Printf(
			TEXT("%s.%u.%u"),
			*DirectoryVersionParts[0],
			CompilerMinor,
			CompilerBuild);
		if (IsPICOMsvcVersionSupported(CompilerVersion, Requirements) &&
			(BestVersion.IsEmpty() || IsPICOVersionAtLeast(CompilerVersion, BestVersion)))
		{
			BestVersion = CompilerVersion;
		}
#endif
	}

	return BestVersion;
}

FString GetBestWindowsSdkVersion()
{
	const FString ProgramFilesX86 = FPlatformMisc::GetEnvironmentVariable(TEXT("ProgramFiles(x86)"));
	const FString WindowsSdkIncludeDir = FPaths::Combine(ProgramFilesX86, TEXT("Windows Kits"), TEXT("10"), TEXT("Include"));
	TArray<FString> VersionDirs;
	IFileManager::Get().FindFiles(VersionDirs, *FPaths::Combine(WindowsSdkIncludeDir, TEXT("*")), false, true);

	FString BestVersion;
	for (const FString& VersionDir : VersionDirs)
	{
		if (BestVersion.IsEmpty() || VersionDir.Compare(BestVersion, ESearchCase::IgnoreCase) > 0)
		{
			BestVersion = VersionDir;
		}
	}

	return BestVersion;
}

TArray<FString> ParseProcessOutputLines(const FString& ProcessOutput)
{
	TArray<FString> Lines;
	ProcessOutput.ParseIntoArrayLines(Lines, true);

	for (FString& Line : Lines)
	{
		Line = TrimPathValue(Line);
	}

	Lines.RemoveAll([](const FString& Line)
	{
		return Line.IsEmpty();
	});

	return Lines;
}

FString GetWindowsSdkIncludeDir()
{
	const FString ProgramFilesX86 = FPlatformMisc::GetEnvironmentVariable(TEXT("ProgramFiles(x86)"));
	return FPaths::Combine(ProgramFilesX86, TEXT("Windows Kits"), TEXT("10"), TEXT("Include"));
}

bool ExecuteProcess(const FString& ExecutablePath, const FString& Arguments, int32& OutReturnCode, FString& OutStdOut, FString& OutStdErr)
{
	if (!IFileManager::Get().FileExists(*ExecutablePath))
	{
		OutReturnCode = -1;
		OutStdOut.Empty();
		OutStdErr = FString::Printf(TEXT("Executable not found: %s"), *ExecutablePath);
		return false;
	}

	return FPlatformProcess::ExecProcess(*ExecutablePath, *Arguments, &OutReturnCode, &OutStdOut, &OutStdErr);
}

struct FAndroidSdkSetupInfo
{
	FPICOAndroidRequirements Requirements;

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
	FString NdkRoot;
	FString NdkRootAlias;
	FString JavaHome;

	FString EffectiveSDKPath;
	FString EffectiveNDKPath;
	FString EffectiveJavaPath;
	FString EffectiveSDKAPILevel;
	FString EffectiveNDKAPILevel;
};

FAndroidSdkSetupInfo GetAndroidSdkSetupInfo()
{
	static const TCHAR* AndroidSDKSettingsSection = TEXT("/Script/AndroidPlatformEditor.AndroidSDKSettings");
	static const TCHAR* AndroidRuntimeSettingsSection = TEXT("/Script/AndroidRuntimeSettings.AndroidRuntimeSettings");

	FAndroidSdkSetupInfo Result;
	Result.Requirements = GetPICOAndroidRequirements();
	Result.bSDKPathSettingFound = GetConfigStringValue(AndroidSDKSettingsSection, TEXT("SDKPath"), GEngineIni, Result.SDKPathSetting);
	Result.bNDKPathSettingFound = GetConfigStringValue(AndroidSDKSettingsSection, TEXT("NDKPath"), GEngineIni, Result.NDKPathSetting);
	Result.bJavaPathSettingFound = GetConfigStringValue(AndroidSDKSettingsSection, TEXT("JavaPath"), GEngineIni, Result.JavaPathSetting);
	Result.bSDKAPILevelFound = GetConfigStringValue(AndroidSDKSettingsSection, TEXT("SDKAPILevel"), GEngineIni, Result.SDKAPILevel);
	Result.bNDKAPILevelFound = GetConfigStringValue(AndroidSDKSettingsSection, TEXT("NDKAPILevel"), GEngineIni, Result.NDKAPILevel);
	Result.bSDKAPILevelOverrideFound = GetConfigStringValue(AndroidRuntimeSettingsSection, TEXT("SDKAPILevelOverride"), GEngineIni, Result.SDKAPILevelOverride);
	Result.bNDKAPILevelOverrideFound = GetConfigStringValue(AndroidRuntimeSettingsSection, TEXT("NDKAPILevelOverride"), GEngineIni, Result.NDKAPILevelOverride);

	Result.SDKPathSetting = TrimDirectoryPathConfigValue(Result.SDKPathSetting);
	Result.NDKPathSetting = TrimDirectoryPathConfigValue(Result.NDKPathSetting);
	Result.JavaPathSetting = TrimDirectoryPathConfigValue(Result.JavaPathSetting);
	Result.SDKAPILevel = Result.SDKAPILevel.TrimStartAndEnd();
	Result.NDKAPILevel = Result.NDKAPILevel.TrimStartAndEnd();
	Result.SDKAPILevelOverride = Result.SDKAPILevelOverride.TrimStartAndEnd();
	Result.NDKAPILevelOverride = Result.NDKAPILevelOverride.TrimStartAndEnd();
	Result.AndroidHome = TrimPathValue(FPlatformMisc::GetEnvironmentVariable(TEXT("ANDROID_HOME")));
	Result.NdkRoot = TrimPathValue(FPlatformMisc::GetEnvironmentVariable(TEXT("NDKROOT")));
	Result.NdkRootAlias = TrimPathValue(FPlatformMisc::GetEnvironmentVariable(TEXT("NDK_ROOT")));
	Result.JavaHome = TrimPathValue(FPlatformMisc::GetEnvironmentVariable(TEXT("JAVA_HOME")));

	Result.EffectiveSDKPath = !Result.SDKPathSetting.IsEmpty() ? Result.SDKPathSetting : Result.AndroidHome;
	Result.EffectiveNDKPath = !Result.NDKPathSetting.IsEmpty() ? Result.NDKPathSetting : (!Result.NdkRoot.IsEmpty() ? Result.NdkRoot : Result.NdkRootAlias);
	Result.EffectiveJavaPath = !Result.JavaPathSetting.IsEmpty() ? Result.JavaPathSetting : Result.JavaHome;
	Result.EffectiveSDKAPILevel = !Result.SDKAPILevelOverride.IsEmpty() ? Result.SDKAPILevelOverride : Result.SDKAPILevel;
	Result.EffectiveNDKAPILevel = !Result.NDKAPILevelOverride.IsEmpty() ? Result.NDKAPILevelOverride : Result.NDKAPILevel;

	return Result;
}

bool DirectoryExists(const FString& Path)
{
	return !Path.IsEmpty() && IFileManager::Get().DirectoryExists(*Path);
}

bool FileExists(const FString& Path)
{
	return !Path.IsEmpty() && IFileManager::Get().FileExists(*Path);
}

FString GetAndroidJavaExecutablePath(const FString& JavaPath)
{
#if PLATFORM_WINDOWS
	return FPaths::Combine(JavaPath, TEXT("bin"), TEXT("java.exe"));
#else
	return FPaths::Combine(JavaPath, TEXT("bin"), TEXT("java"));
#endif
}

TSharedRef<FJsonObject> AndroidSdkSetupInfoToJson(const FAndroidSdkSetupInfo& Info)
{
	const TSharedRef<FJsonObject> Evidence = MakeShared<FJsonObject>();
	Evidence->SetStringField(TEXT("androidSDKSettingsSection"), TEXT("/Script/AndroidPlatformEditor.AndroidSDKSettings"));
	Evidence->SetStringField(TEXT("engineIni"), GEngineIni);
	Evidence->SetStringField(TEXT("setupAndroidScript"), Info.Requirements.SetupScript);
	Evidence->SetStringField(TEXT("expectedPlatform"), Info.Requirements.Platform);
	Evidence->SetStringField(TEXT("expectedBuildTools"), Info.Requirements.BuildTools);
	Evidence->SetStringField(TEXT("expectedCMake"), Info.Requirements.CMake);
	Evidence->SetStringField(TEXT("expectedNdk"), Info.Requirements.Ndk);
	Evidence->SetStringField(TEXT("requirementsSource"), Info.Requirements.SourceFile);
	Evidence->SetBoolField(TEXT("requirementsLoadedFromEngine"), Info.Requirements.bLoadedFromEngine);
	Evidence->SetBoolField(TEXT("requirementsLoadedFromAndroidSdkJson"), Info.Requirements.bLoadedFromAndroidSdkJson);
	Evidence->SetStringField(TEXT("setupRequirementsSource"), Info.Requirements.SetupScript);
	Evidence->SetBoolField(TEXT("requirementsLoadedFromSetupScript"), Info.Requirements.bLoadedFromSetupScript);
	Evidence->SetBoolField(TEXT("sdkPathSettingFound"), Info.bSDKPathSettingFound);
	Evidence->SetStringField(TEXT("sdkPathSetting"), Info.SDKPathSetting);
	Evidence->SetBoolField(TEXT("ndkPathSettingFound"), Info.bNDKPathSettingFound);
	Evidence->SetStringField(TEXT("ndkPathSetting"), Info.NDKPathSetting);
	Evidence->SetBoolField(TEXT("javaPathSettingFound"), Info.bJavaPathSettingFound);
	Evidence->SetStringField(TEXT("javaPathSetting"), Info.JavaPathSetting);
	Evidence->SetBoolField(TEXT("sdkApiLevelFound"), Info.bSDKAPILevelFound);
	Evidence->SetStringField(TEXT("sdkApiLevel"), Info.SDKAPILevel);
	Evidence->SetBoolField(TEXT("ndkApiLevelFound"), Info.bNDKAPILevelFound);
	Evidence->SetStringField(TEXT("ndkApiLevel"), Info.NDKAPILevel);
	Evidence->SetBoolField(TEXT("sdkApiLevelOverrideFound"), Info.bSDKAPILevelOverrideFound);
	Evidence->SetStringField(TEXT("sdkApiLevelOverride"), Info.SDKAPILevelOverride);
	Evidence->SetBoolField(TEXT("ndkApiLevelOverrideFound"), Info.bNDKAPILevelOverrideFound);
	Evidence->SetStringField(TEXT("ndkApiLevelOverride"), Info.NDKAPILevelOverride);
	Evidence->SetStringField(TEXT("ANDROID_HOME"), Info.AndroidHome);
	Evidence->SetStringField(TEXT("NDKROOT"), Info.NdkRoot);
	Evidence->SetStringField(TEXT("NDK_ROOT"), Info.NdkRootAlias);
	Evidence->SetStringField(TEXT("JAVA_HOME"), Info.JavaHome);
	Evidence->SetStringField(TEXT("effectiveSDKPath"), Info.EffectiveSDKPath);
	Evidence->SetStringField(TEXT("effectiveNDKPath"), Info.EffectiveNDKPath);
	Evidence->SetStringField(TEXT("effectiveJavaPath"), Info.EffectiveJavaPath);
	Evidence->SetStringField(TEXT("effectiveSDKAPILevel"), Info.EffectiveSDKAPILevel);
	Evidence->SetStringField(TEXT("effectiveNDKAPILevel"), Info.EffectiveNDKAPILevel);
	return Evidence;
}

void AddAndroidSdkExpectedVersionsHealthCheck(TArray<TSharedPtr<FJsonValue>>& Checks)
{
	const FPICOAndroidRequirements Requirements = GetPICOAndroidRequirements();

	const TSharedRef<FJsonObject> Evidence = MakeShared<FJsonObject>();
	Evidence->SetStringField(TEXT("setupAndroidScript"), Requirements.SetupScript);
	Evidence->SetBoolField(TEXT("setupAndroidScriptExists"), FileExists(Requirements.SetupScript));
	Evidence->SetStringField(TEXT("expectedPlatform"), Requirements.Platform);
	Evidence->SetStringField(TEXT("expectedBuildTools"), Requirements.BuildTools);
	Evidence->SetStringField(TEXT("expectedCMake"), Requirements.CMake);
	Evidence->SetStringField(TEXT("expectedNdk"), Requirements.Ndk);
	Evidence->SetStringField(TEXT("requirementsSource"), Requirements.SourceFile);
	Evidence->SetBoolField(TEXT("requirementsLoadedFromEngine"), Requirements.bLoadedFromEngine);
	Evidence->SetBoolField(TEXT("requirementsLoadedFromAndroidSdkJson"), Requirements.bLoadedFromAndroidSdkJson);
	Evidence->SetStringField(TEXT("setupRequirementsSource"), Requirements.SetupScript);
	Evidence->SetBoolField(TEXT("requirementsLoadedFromSetupScript"), Requirements.bLoadedFromSetupScript);

	const TSharedRef<FJsonObject> Check = MakeShared<FJsonObject>();
	Check->SetStringField(TEXT("id"), TEXT("android.sdk_setup.expected_versions"));
	Check->SetStringField(TEXT("category"), TEXT("android"));
	Check->SetStringField(TEXT("status"), Requirements.bLoadedFromEngine ? TEXT("info") : TEXT("error"));
	Check->SetObjectField(TEXT("evidence"), Evidence);
	Check->SetStringField(
		TEXT("message"),
		Requirements.bLoadedFromEngine
			? TEXT("Android requirements were loaded from the current engine, including any explicit defaults from its platform setup script.")
			: TEXT("The current engine's Android SDK requirements could not be loaded; compatibility cannot be inferred from a fixed fallback."));
	Check->SetStringField(
		TEXT("fixSuggestion"),
		TEXT("Use the Android setup script and SDK metadata shipped with the current engine when components are missing or stale."));
	Checks.Add(MakeShared<FJsonValueObject>(Check));
}

void AddAndroidSdkPathsHealthCheck(TArray<TSharedPtr<FJsonValue>>& Checks)
{
	const FAndroidSdkSetupInfo Info = GetAndroidSdkSetupInfo();
	const TSharedRef<FJsonObject> Evidence = AndroidSdkSetupInfoToJson(Info);

	const bool bSDKPathExists = DirectoryExists(Info.EffectiveSDKPath);
	const bool bNDKPathExists = DirectoryExists(Info.EffectiveNDKPath);
	const bool bJavaPathExists = DirectoryExists(Info.EffectiveJavaPath);
	const FString JavaExecutablePath = GetAndroidJavaExecutablePath(Info.EffectiveJavaPath);
	const bool bJavaExecutableExists = FileExists(JavaExecutablePath);
	const FString JavaReleasePath = FPaths::Combine(Info.EffectiveJavaPath, TEXT("release"));
	int32 JavaMajorVersion = 0;
	FString JavaVersion;
	const bool bJavaVersionSupported =
		Info.Requirements.bLoadedJavaRequirement &&
		GetPICOJavaMajorVersion(Info.EffectiveJavaPath, JavaMajorVersion, JavaVersion) &&
		JavaMajorVersion >= Info.Requirements.MinimumJavaMajor;

	Evidence->SetBoolField(TEXT("effectiveSDKPathExists"), bSDKPathExists);
	Evidence->SetBoolField(TEXT("effectiveNDKPathExists"), bNDKPathExists);
	Evidence->SetBoolField(TEXT("effectiveJavaPathExists"), bJavaPathExists);
	Evidence->SetStringField(TEXT("effectiveJavaExecutable"), JavaExecutablePath);
	Evidence->SetBoolField(TEXT("effectiveJavaExecutableExists"), bJavaExecutableExists);
	Evidence->SetStringField(TEXT("effectiveJavaReleaseFile"), JavaReleasePath);
	Evidence->SetBoolField(TEXT("effectiveJavaReleaseFileExists"), FileExists(JavaReleasePath));
	Evidence->SetStringField(TEXT("effectiveJavaVersion"), JavaVersion);
	Evidence->SetNumberField(TEXT("effectiveJavaMajorVersion"), JavaMajorVersion);
	Evidence->SetBoolField(TEXT("effectiveJavaVersionSupported"), bJavaVersionSupported);
	Evidence->SetNumberField(TEXT("minimumJavaMajor"), Info.Requirements.MinimumJavaMajor);
	Evidence->SetStringField(TEXT("javaRequirementSource"), Info.Requirements.JavaRequirementSource);
	Evidence->SetBoolField(TEXT("javaRequirementLoaded"), Info.Requirements.bLoadedJavaRequirement);

	const bool bAllPathsConfigured = !Info.EffectiveSDKPath.IsEmpty() && !Info.EffectiveNDKPath.IsEmpty() && !Info.EffectiveJavaPath.IsEmpty();
	const bool bAllPathsValid = bSDKPathExists && bNDKPathExists && bJavaPathExists && bJavaExecutableExists && bJavaVersionSupported;

	const TSharedRef<FJsonObject> Check = MakeShared<FJsonObject>();
	Check->SetStringField(TEXT("id"), TEXT("android.sdk_paths.configured"));
	Check->SetStringField(TEXT("category"), TEXT("android"));
	Check->SetObjectField(TEXT("evidence"), Evidence);
	Check->SetStringField(TEXT("status"), bAllPathsConfigured && bAllPathsValid ? TEXT("pass") : TEXT("error"));
	Check->SetStringField(
		TEXT("message"),
		bAllPathsConfigured && bAllPathsValid
			? FString::Printf(
				TEXT("Android SDK, NDK, and Java %d+ paths are configured and valid."),
				Info.Requirements.MinimumJavaMajor)
			: TEXT("Android SDK, NDK, or Java path is missing or does not satisfy the requirements parsed from the current engine."));
	Check->SetStringField(
		TEXT("fixSuggestion"),
		TEXT("Run the current engine's platform-specific Android setup script, then clear stale Android SDK overrides or update them to the installed SDK, NDK, and Java paths."));
	Checks.Add(MakeShared<FJsonValueObject>(Check));
}

void AddAndroidSdkSettingsConflictHealthCheck(TArray<TSharedPtr<FJsonValue>>& Checks)
{
	const FAndroidSdkSetupInfo Info = GetAndroidSdkSetupInfo();
	const TSharedRef<FJsonObject> Evidence = AndroidSdkSetupInfoToJson(Info);

	TArray<TSharedPtr<FJsonValue>> Conflicts;
	if (!Info.SDKPathSetting.IsEmpty() && !Info.AndroidHome.IsEmpty() && !AreNormalizedPathsEqual(Info.SDKPathSetting, Info.AndroidHome))
	{
		Conflicts.Add(MakeStringJsonValue(TEXT("SDKPath overrides ANDROID_HOME with a different path.")));
	}
	if (!Info.NDKPathSetting.IsEmpty() && !Info.NdkRoot.IsEmpty() && !AreNormalizedPathsEqual(Info.NDKPathSetting, Info.NdkRoot))
	{
		Conflicts.Add(MakeStringJsonValue(TEXT("NDKPath overrides NDKROOT with a different path.")));
	}
	if (!Info.JavaPathSetting.IsEmpty() && !Info.JavaHome.IsEmpty() && !AreNormalizedPathsEqual(Info.JavaPathSetting, Info.JavaHome))
	{
		Conflicts.Add(MakeStringJsonValue(TEXT("JavaPath overrides JAVA_HOME with a different path.")));
	}
	if (!Info.NdkRoot.IsEmpty() && !Info.NdkRootAlias.IsEmpty() && !AreNormalizedPathsEqual(Info.NdkRoot, Info.NdkRootAlias))
	{
		Conflicts.Add(MakeStringJsonValue(TEXT("NDKROOT and NDK_ROOT point to different paths.")));
	}

	Evidence->SetArrayField(TEXT("conflicts"), Conflicts);

	const bool bHasConflicts = Conflicts.Num() > 0;
	const TSharedRef<FJsonObject> Check = MakeShared<FJsonObject>();
	Check->SetStringField(TEXT("id"), TEXT("android.sdk_settings.override_conflict"));
	Check->SetStringField(TEXT("category"), TEXT("android"));
	Check->SetStringField(TEXT("status"), bHasConflicts ? TEXT("warning") : TEXT("pass"));
	Check->SetObjectField(TEXT("evidence"), Evidence);
	Check->SetStringField(
		TEXT("message"),
		bHasConflicts
			? TEXT("Android SDK settings contain explicit path overrides that differ from environment variables. These global user settings may be stale from another engine version.")
			: TEXT("Android SDK settings do not conflict with the Android environment variables checked by Unreal Build Tool."));
	Check->SetStringField(
		TEXT("fixSuggestion"),
		TEXT("If the overrides are stale, clear Project Settings > Platforms > Android SDK path fields so Unreal falls back to ANDROID_HOME/NDKROOT/JAVA_HOME, or update all fields to the toolchain installed by the current engine's setup script."));
	Checks.Add(MakeShared<FJsonValueObject>(Check));
}

void AddAndroidSdkApiLevelHealthCheck(TArray<TSharedPtr<FJsonValue>>& Checks)
{
	const FAndroidSdkSetupInfo Info = GetAndroidSdkSetupInfo();
	int32 RequiredSDKAPILevel = 0;
	const bool bRequiredSDKAPILevelParsed = ParseAndroidApiLevel(Info.Requirements.Platform, RequiredSDKAPILevel);
	int32 RequiredNDKAPILevel = 0;
	const bool bRequiredNDKAPILevelParsed = ParseAndroidApiLevel(Info.Requirements.DefaultNdkApiLevel, RequiredNDKAPILevel);
	int32 SDKAPILevelNumber = 0;
	int32 NDKAPILevelNumber = 0;
	const bool bSDKAPILevelIsAlias = Info.EffectiveSDKAPILevel.Equals(TEXT("latest"), ESearchCase::IgnoreCase) || Info.EffectiveSDKAPILevel.Equals(TEXT("matchndk"), ESearchCase::IgnoreCase);
	const bool bNDKAPILevelIsAlias = Info.EffectiveNDKAPILevel.Equals(TEXT("latest"), ESearchCase::IgnoreCase);
	const bool bSDKAPILevelParsed = ParseAndroidApiLevel(Info.EffectiveSDKAPILevel, SDKAPILevelNumber);
	const bool bNDKAPILevelParsed = ParseAndroidApiLevel(Info.EffectiveNDKAPILevel, NDKAPILevelNumber);
	const bool bEngineApiRequirementsLoaded =
		Info.Requirements.bLoadedFromEngine &&
		Info.Requirements.bLoadedDefaultApiLevels &&
		bRequiredSDKAPILevelParsed;
	const bool bSDKAPILevelAcceptable =
		bEngineApiRequirementsLoaded &&
		(bSDKAPILevelIsAlias || (bSDKAPILevelParsed && SDKAPILevelNumber >= RequiredSDKAPILevel));
	const bool bNDKAPILevelAcceptable =
		bEngineApiRequirementsLoaded &&
		(bNDKAPILevelIsAlias ||
			Info.EffectiveNDKAPILevel.Equals(Info.Requirements.DefaultNdkApiLevel, ESearchCase::IgnoreCase) ||
			(bRequiredNDKAPILevelParsed && bNDKAPILevelParsed && NDKAPILevelNumber >= RequiredNDKAPILevel));

	const TSharedRef<FJsonObject> Evidence = AndroidSdkSetupInfoToJson(Info);
	Evidence->SetStringField(TEXT("engineDefaultSDKAPILevel"), Info.Requirements.DefaultSDKApiLevel);
	Evidence->SetStringField(TEXT("engineDefaultNDKAPILevel"), Info.Requirements.DefaultNdkApiLevel);
	Evidence->SetStringField(TEXT("engineApiRequirementsSource"), Info.Requirements.BaseEngineConfig);
	Evidence->SetBoolField(TEXT("engineApiRequirementsLoaded"), bEngineApiRequirementsLoaded);
	Evidence->SetBoolField(TEXT("sdkApiLevelIsAlias"), bSDKAPILevelIsAlias);
	Evidence->SetBoolField(TEXT("sdkApiLevelParsed"), bSDKAPILevelParsed);
	Evidence->SetNumberField(TEXT("sdkApiLevelNumber"), SDKAPILevelNumber);
	Evidence->SetBoolField(TEXT("ndkApiLevelIsAlias"), bNDKAPILevelIsAlias);
	Evidence->SetBoolField(TEXT("ndkApiLevelParsed"), bNDKAPILevelParsed);
	Evidence->SetNumberField(TEXT("ndkApiLevelNumber"), NDKAPILevelNumber);

	const bool bHasSDKAPILevel = !Info.EffectiveSDKAPILevel.IsEmpty();
	const bool bHasNDKAPILevel = !Info.EffectiveNDKAPILevel.IsEmpty();
	const bool bMissingApiLevel = !bHasSDKAPILevel || !bHasNDKAPILevel;
	const bool bHasError = !bEngineApiRequirementsLoaded || (bHasNDKAPILevel && !bNDKAPILevelAcceptable);
	const bool bHasWarning = bMissingApiLevel || (bHasSDKAPILevel && !bSDKAPILevelAcceptable);

	const TSharedRef<FJsonObject> Check = MakeShared<FJsonObject>();
	Check->SetStringField(TEXT("id"), TEXT("android.sdk_api_levels.configured"));
	Check->SetStringField(TEXT("category"), TEXT("android"));
	Check->SetStringField(TEXT("status"), bHasError ? TEXT("error") : (bHasWarning ? TEXT("warning") : TEXT("pass")));
	Check->SetObjectField(TEXT("evidence"), Evidence);
	Check->SetStringField(
		TEXT("message"),
		(!bHasError && !bHasWarning)
			? TEXT("Android SDK and NDK API level settings are compatible with the current engine baseline.")
			: TEXT("Android SDK or NDK API level settings may be stale or lower than the current engine baseline."));
	Check->SetStringField(
		TEXT("fixSuggestion"),
		bEngineApiRequirementsLoaded
			? FString::Printf(
				TEXT("Use SDKAPILevel=%s or %s+, and NDKAPILevel=%s or a compatible later value, as declared by the current engine."),
				*Info.Requirements.DefaultSDKApiLevel,
				*Info.Requirements.Platform,
				*Info.Requirements.DefaultNdkApiLevel)
			: TEXT("Read the current engine Android SDK metadata and BaseEngine.ini before selecting SDKAPILevel or NDKAPILevel."));
	Checks.Add(MakeShared<FJsonValueObject>(Check));
}

void AddAndroidSdkComponentsHealthCheck(TArray<TSharedPtr<FJsonValue>>& Checks)
{
	const FAndroidSdkSetupInfo Info = GetAndroidSdkSetupInfo();
	const FString ExpectedPlatformPath = FPaths::Combine(Info.EffectiveSDKPath, TEXT("platforms"), Info.Requirements.Platform);
	const FString ExpectedBuildToolsPath = FPaths::Combine(Info.EffectiveSDKPath, TEXT("build-tools"), Info.Requirements.BuildTools);
	const FString ExpectedCMakePath = FPaths::Combine(Info.EffectiveSDKPath, TEXT("cmake"), Info.Requirements.CMake);
	const FString ExpectedNdkSideBySidePath = FPaths::Combine(Info.EffectiveSDKPath, TEXT("ndk"), Info.Requirements.Ndk);
	const FString ExpectedNdkToolchainPath = FPaths::Combine(Info.EffectiveNDKPath, TEXT("toolchains"), TEXT("llvm"));
	const bool bExpectedPlatformInstalled = DirectoryExists(ExpectedPlatformPath);
	const bool bExpectedBuildToolsInstalled = DirectoryExists(ExpectedBuildToolsPath);
	const bool bExpectedCMakeInstalled = DirectoryExists(ExpectedCMakePath);
	const bool bExpectedNdkInstalledUnderSdk = DirectoryExists(ExpectedNdkSideBySidePath);
	const bool bEffectiveNdkHasToolchain = DirectoryExists(ExpectedNdkToolchainPath);
	const FString EffectiveNdkVersion = FPaths::GetCleanFilename(Info.EffectiveNDKPath);
	const bool bEffectiveNdkVersionMatches = EffectiveNdkVersion.Equals(Info.Requirements.Ndk, ESearchCase::IgnoreCase);
	const bool bAllExpectedComponentsInstalled =
		Info.Requirements.bLoadedFromEngine &&
		bExpectedPlatformInstalled &&
		bExpectedBuildToolsInstalled &&
		bExpectedCMakeInstalled &&
		(bExpectedNdkInstalledUnderSdk || (bEffectiveNdkVersionMatches && bEffectiveNdkHasToolchain));

	const TSharedRef<FJsonObject> Evidence = AndroidSdkSetupInfoToJson(Info);
	Evidence->SetStringField(TEXT("expectedPlatformPath"), ExpectedPlatformPath);
	Evidence->SetBoolField(TEXT("expectedPlatformInstalled"), bExpectedPlatformInstalled);
	Evidence->SetStringField(TEXT("expectedBuildToolsPath"), ExpectedBuildToolsPath);
	Evidence->SetBoolField(TEXT("expectedBuildToolsInstalled"), bExpectedBuildToolsInstalled);
	Evidence->SetStringField(TEXT("expectedCMakePath"), ExpectedCMakePath);
	Evidence->SetBoolField(TEXT("expectedCMakeInstalled"), bExpectedCMakeInstalled);
	Evidence->SetStringField(TEXT("expectedNdkSideBySidePath"), ExpectedNdkSideBySidePath);
	Evidence->SetBoolField(TEXT("expectedNdkInstalledUnderSdk"), bExpectedNdkInstalledUnderSdk);
	Evidence->SetStringField(TEXT("effectiveNdkVersion"), EffectiveNdkVersion);
	Evidence->SetBoolField(TEXT("effectiveNdkVersionMatches"), bEffectiveNdkVersionMatches);
	Evidence->SetStringField(TEXT("effectiveNdkToolchainPath"), ExpectedNdkToolchainPath);
	Evidence->SetBoolField(TEXT("effectiveNdkHasToolchain"), bEffectiveNdkHasToolchain);

	const TSharedRef<FJsonObject> Check = MakeShared<FJsonObject>();
	Check->SetStringField(TEXT("id"), TEXT("android.sdk_components.installed"));
	Check->SetStringField(TEXT("category"), TEXT("android"));
	Check->SetStringField(TEXT("status"), bAllExpectedComponentsInstalled ? TEXT("pass") : TEXT("error"));
	Check->SetObjectField(TEXT("evidence"), Evidence);
	Check->SetStringField(
		TEXT("message"),
		bAllExpectedComponentsInstalled
			? TEXT("Android SDK components required by the current engine are installed.")
			: TEXT("One or more Android SDK components required by the current engine are missing or the effective NDK version does not match."));
	Check->SetStringField(
		TEXT("fixSuggestion"),
		FString::Printf(TEXT("Run %s. Expected components are platform %s, build-tools %s, CMake %s, and NDK %s."), *Info.Requirements.SetupScript, *Info.Requirements.Platform, *Info.Requirements.BuildTools, *Info.Requirements.CMake, *Info.Requirements.Ndk));
	Checks.Add(MakeShared<FJsonValueObject>(Check));
}

void AddPICOAndroidApiMinimumHealthCheck(TArray<TSharedPtr<FJsonValue>>& Checks)
{
	static const TCHAR* AndroidSection = TEXT("/Script/AndroidRuntimeSettings.AndroidRuntimeSettings");
	const FPICOOpenXRRequirements PICORequirements = GetPICOOpenXRRequirements();

	int32 MinSDKVersion = 0;
	int32 TargetSDKVersion = 0;
	const bool bMinFound = GetConfigIntValue(AndroidSection, TEXT("MinSDKVersion"), GEngineIni, MinSDKVersion);
	const bool bTargetFound = GetConfigIntValue(AndroidSection, TEXT("TargetSDKVersion"), GEngineIni, TargetSDKVersion);
	const bool bValid =
		PICORequirements.bLoadedAndroidApiRequirements &&
		bMinFound &&
		bTargetFound &&
		MinSDKVersion >= PICORequirements.MinimumAndroidApiLevel &&
		TargetSDKVersion >= PICORequirements.TargetAndroidApiLevel;

	const TSharedRef<FJsonObject> Evidence = MakeShared<FJsonObject>();
	Evidence->SetBoolField(TEXT("minSDKVersionFound"), bMinFound);
	Evidence->SetNumberField(TEXT("minSDKVersion"), MinSDKVersion);
	Evidence->SetBoolField(TEXT("targetSDKVersionFound"), bTargetFound);
	Evidence->SetNumberField(TEXT("targetSDKVersion"), TargetSDKVersion);
	Evidence->SetNumberField(TEXT("picoMinimumApiLevel"), PICORequirements.MinimumAndroidApiLevel);
	Evidence->SetNumberField(TEXT("picoTargetApiLevel"), PICORequirements.TargetAndroidApiLevel);
	Evidence->SetStringField(TEXT("picoOpenXRVersion"), PICORequirements.VersionName);
	Evidence->SetStringField(TEXT("source"), PICORequirements.VerificationSourceFile);
	Evidence->SetBoolField(TEXT("requirementsLoaded"), PICORequirements.bLoadedAndroidApiRequirements);

	const TSharedRef<FJsonObject> Check = MakeShared<FJsonObject>();
	Check->SetStringField(TEXT("id"), TEXT("android.pico_api_minimums"));
	Check->SetStringField(TEXT("category"), TEXT("android"));
	Check->SetStringField(TEXT("status"), bValid ? TEXT("pass") : TEXT("error"));
	Check->SetObjectField(TEXT("evidence"), Evidence);
	Check->SetStringField(
		TEXT("message"),
		bValid
			? TEXT("Android minimum and target SDK versions satisfy the requirements parsed from the current PICOOpenXR plugin.")
			: (PICORequirements.bLoadedAndroidApiRequirements
				? FString::Printf(
					TEXT("PICOOpenXR %s requires MinSDKVersion >= %d and TargetSDKVersion >= %d."),
					*PICORequirements.VersionName,
					PICORequirements.MinimumAndroidApiLevel,
					PICORequirements.TargetAndroidApiLevel)
				: TEXT("The Android API requirements could not be read from the current PICOOpenXR plugin source.")));
	Check->SetStringField(
		TEXT("fixSuggestion"),
		PICORequirements.bLoadedAndroidApiRequirements
			? FString::Printf(
				TEXT("Set Minimum SDK Version to at least %d and Target SDK Version to at least %d."),
				PICORequirements.MinimumAndroidApiLevel,
				PICORequirements.TargetAndroidApiLevel)
			: TEXT("Inspect the current PICOOpenXR Portal verification source before changing Android API settings."));
	Checks.Add(MakeShared<FJsonValueObject>(Check));
}

void AddProjectTypeHealthCheck(TArray<TSharedPtr<FJsonValue>>& Checks)
{
	const FProjectCodeInfo ProjectCodeInfo = GetProjectCodeInfo();
	const bool bIsCPlusPlusProject = ProjectCodeInfo.IsCPlusPlusProject();

	const TSharedRef<FJsonObject> Evidence = MakeShared<FJsonObject>();
	Evidence->SetStringField(TEXT("projectFile"), FPaths::GetProjectFilePath());
	Evidence->SetStringField(TEXT("projectDir"), FPaths::ProjectDir());
	Evidence->SetStringField(TEXT("sourceDir"), FPaths::GameSourceDir());
	Evidence->SetBoolField(TEXT("projectDescriptorHasModules"), ProjectCodeInfo.bProjectDescriptorHasModules);
	Evidence->SetNumberField(TEXT("targetFileCount"), ProjectCodeInfo.TargetFiles.Num());
	Evidence->SetNumberField(TEXT("buildFileCount"), ProjectCodeInfo.BuildFiles.Num());
	Evidence->SetNumberField(TEXT("cppFileCount"), ProjectCodeInfo.CppFiles.Num());
	Evidence->SetNumberField(TEXT("headerFileCount"), ProjectCodeInfo.HeaderFiles.Num());

	const TSharedRef<FJsonObject> Check = MakeShared<FJsonObject>();
	Check->SetStringField(TEXT("id"), TEXT("project.type"));
	Check->SetStringField(TEXT("category"), TEXT("project"));
	Check->SetStringField(TEXT("status"), TEXT("info"));
	Check->SetObjectField(TEXT("evidence"), Evidence);
	Check->SetStringField(
		TEXT("message"),
		bIsCPlusPlusProject
			? TEXT("This is a C++ Unreal project. Native project and plugin source changes require a working C++ compiler toolchain.")
			: TEXT("This appears to be a Blueprint-only Unreal project. Project gameplay code does not require a C++ toolchain, but project-local plugin source rebuilds still do."));
	Check->SetStringField(
		TEXT("fixSuggestion"),
		bIsCPlusPlusProject
			? TEXT("Verify the host compiler toolchain before editing or rebuilding C++ project/plugin source.")
			: TEXT("If adding C++ code or rebuilding source plugins, install the host compiler toolchain first."));

	Checks.Add(MakeShared<FJsonValueObject>(Check));
}

void AddCppToolchainHealthCheck(TArray<TSharedPtr<FJsonValue>>& Checks)
{
	const FProjectCodeInfo ProjectCodeInfo = GetProjectCodeInfo();
	const bool bIsCPlusPlusProject = ProjectCodeInfo.IsCPlusPlusProject();

	const TSharedRef<FJsonObject> Evidence = MakeShared<FJsonObject>();
	Evidence->SetBoolField(TEXT("isCPlusPlusProject"), bIsCPlusPlusProject);

#if PLATFORM_WINDOWS
	const FPICOWindowsCompilerRequirements CompilerRequirements = GetPICOWindowsCompilerRequirements();
	const FString ProgramFilesX86 = FPlatformMisc::GetEnvironmentVariable(TEXT("ProgramFiles(x86)"));
	const FString VsWherePath = FPaths::Combine(ProgramFilesX86, TEXT("Microsoft Visual Studio"), TEXT("Installer"), TEXT("vswhere.exe"));
	const FString VsWhereArgs = TEXT("-all -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath");

	int32 VsWhereReturnCode = -1;
	FString VsWhereStdOut;
	FString VsWhereStdErr;
	const bool bRanVsWhere = ExecuteProcess(VsWherePath, VsWhereArgs, VsWhereReturnCode, VsWhereStdOut, VsWhereStdErr);
	const TArray<FString> VisualStudioInstallDirs = ParseProcessOutputLines(VsWhereStdOut);
	FString SelectedVisualStudioInstallDir;
	FString BestMsvcVersion;
	for (const FString& VisualStudioInstallDir : VisualStudioInstallDirs)
	{
		const FString CandidateMsvcVersion = GetBestSupportedMsvcVersion(VisualStudioInstallDir, CompilerRequirements);
		if (!CandidateMsvcVersion.IsEmpty() &&
			(BestMsvcVersion.IsEmpty() || CandidateMsvcVersion.Compare(BestMsvcVersion, ESearchCase::IgnoreCase) > 0))
		{
			SelectedVisualStudioInstallDir = VisualStudioInstallDir;
			BestMsvcVersion = CandidateMsvcVersion;
		}
	}
	const bool bHasSupportedMsvc = !BestMsvcVersion.IsEmpty();
	const FString WindowsSdkIncludeDir = GetWindowsSdkIncludeDir();
	const FString BestWindowsSdkVersion = GetBestWindowsSdkVersion();
	const bool bHasWindowsSdk = !BestWindowsSdkVersion.IsEmpty();
	const bool bHasVisualStudioToolchain = bRanVsWhere && VsWhereReturnCode == 0 && !SelectedVisualStudioInstallDir.IsEmpty() && bHasSupportedMsvc && bHasWindowsSdk;

	TArray<TSharedPtr<FJsonValue>> VisualStudioInstallDirValues;
	for (const FString& VisualStudioInstallDir : VisualStudioInstallDirs)
	{
		VisualStudioInstallDirValues.Add(MakeStringJsonValue(VisualStudioInstallDir));
	}

	Evidence->SetStringField(TEXT("hostPlatform"), TEXT("Windows"));
	Evidence->SetStringField(TEXT("vswherePath"), VsWherePath);
	Evidence->SetBoolField(TEXT("vswhereExists"), IFileManager::Get().FileExists(*VsWherePath));
	Evidence->SetBoolField(TEXT("vswhereRan"), bRanVsWhere);
	Evidence->SetNumberField(TEXT("vswhereReturnCode"), VsWhereReturnCode);
	Evidence->SetArrayField(TEXT("visualStudioInstallDirs"), VisualStudioInstallDirValues);
	Evidence->SetStringField(TEXT("selectedVisualStudioInstallDir"), SelectedVisualStudioInstallDir);
	Evidence->SetStringField(TEXT("bestMsvcVersion"), BestMsvcVersion);
	Evidence->SetStringField(TEXT("minimumMsvcVersion"), CompilerRequirements.MinimumVersion);
	Evidence->SetStringField(TEXT("compilerRequirementsSource"), CompilerRequirements.SourceFile);
	Evidence->SetBoolField(TEXT("compilerRequirementsLoadedFromEngine"), CompilerRequirements.bLoadedFromEngine);
	TArray<TSharedPtr<FJsonValue>> BannedMsvcRanges;
	for (const FString& Range : CompilerRequirements.BannedVersionRanges)
	{
		BannedMsvcRanges.Add(MakeStringJsonValue(Range));
	}
	Evidence->SetArrayField(TEXT("bannedMsvcVersionRanges"), BannedMsvcRanges);
	Evidence->SetBoolField(TEXT("hasSupportedMsvc"), bHasSupportedMsvc);
	Evidence->SetStringField(TEXT("windowsSdkIncludeDir"), WindowsSdkIncludeDir);
	Evidence->SetStringField(TEXT("bestWindowsSdkVersion"), BestWindowsSdkVersion);
	Evidence->SetBoolField(TEXT("hasWindowsSdk"), bHasWindowsSdk);
	if (!VsWhereStdErr.IsEmpty())
	{
		Evidence->SetStringField(TEXT("vswhereStdErr"), VsWhereStdErr);
	}

	const bool bShouldBlock = bIsCPlusPlusProject && !bHasVisualStudioToolchain;
	const TSharedRef<FJsonObject> Check = MakeShared<FJsonObject>();
	Check->SetStringField(TEXT("id"), TEXT("host.cpp_toolchain.available"));
	Check->SetStringField(TEXT("category"), TEXT("host"));
	Check->SetStringField(TEXT("status"), bHasVisualStudioToolchain ? TEXT("pass") : (bShouldBlock ? TEXT("error") : TEXT("warning")));
	Check->SetObjectField(TEXT("evidence"), Evidence);
	Check->SetStringField(
		TEXT("message"),
		bHasVisualStudioToolchain
			? FString::Printf(TEXT("Windows C++ compiler toolchain is available. Detected MSVC %s and Windows SDK %s."), *BestMsvcVersion, *BestWindowsSdkVersion)
			: TEXT("Windows C++ compiler toolchain was not detected or does not satisfy the current engine's Windows_SDK.json requirements."));
	Check->SetStringField(
		TEXT("fixSuggestion"),
		CompilerRequirements.bLoadedFromEngine
			? FString::Printf(
				TEXT("Install a Visual Studio C++ toolchain at or above %s that is not in the banned ranges declared by %s, plus a Windows SDK."),
				*CompilerRequirements.MinimumVersion,
				*CompilerRequirements.SourceFile)
			: TEXT("Read the current engine's Windows_SDK.json and install a matching Visual Studio C++ toolchain and Windows SDK."));
	Checks.Add(MakeShared<FJsonValueObject>(Check));
#elif PLATFORM_MAC
	int32 ClangReturnCode = -1;
	FString ClangStdOut;
	FString ClangStdErr;
	const bool bRanClang = FPlatformProcess::ExecProcess(TEXT("/usr/bin/xcrun"), TEXT("--find clang"), &ClangReturnCode, &ClangStdOut, &ClangStdErr);
	const bool bHasClang = bRanClang && ClangReturnCode == 0 && !ClangStdOut.TrimStartAndEnd().IsEmpty();
	const bool bShouldBlock = bIsCPlusPlusProject && !bHasClang;
	Evidence->SetStringField(TEXT("hostPlatform"), TEXT("Mac"));
	Evidence->SetBoolField(TEXT("xcrunFindClangRan"), bRanClang);
	Evidence->SetNumberField(TEXT("xcrunFindClangReturnCode"), ClangReturnCode);
	Evidence->SetStringField(TEXT("clangPath"), ClangStdOut.TrimStartAndEnd());
	const TSharedRef<FJsonObject> Check = MakeShared<FJsonObject>();
	Check->SetStringField(TEXT("id"), TEXT("host.cpp_toolchain.available"));
	Check->SetStringField(TEXT("category"), TEXT("host"));
	Check->SetStringField(TEXT("status"), bHasClang ? TEXT("pass") : (bShouldBlock ? TEXT("error") : TEXT("warning")));
	Check->SetObjectField(TEXT("evidence"), Evidence);
	Check->SetStringField(TEXT("message"), bHasClang ? TEXT("Clang toolchain is available through Xcode command line tools.") : TEXT("Clang toolchain was not detected."));
	Check->SetStringField(TEXT("fixSuggestion"), TEXT("Install Xcode command line tools or the required LLVM/Clang toolchain before compiling C++ project/plugin source."));
	Checks.Add(MakeShared<FJsonValueObject>(Check));
#else
	int32 ClangReturnCode = -1;
	FString ClangStdOut;
	FString ClangStdErr;
	const bool bRanClang = FPlatformProcess::ExecProcess(TEXT("/usr/bin/env"), TEXT("clang --version"), &ClangReturnCode, &ClangStdOut, &ClangStdErr);
	const bool bHasClang = bRanClang && ClangReturnCode == 0;
	const bool bShouldBlock = bIsCPlusPlusProject && !bHasClang;
	Evidence->SetStringField(TEXT("hostPlatform"), TEXT("Linux/Unix"));
	Evidence->SetBoolField(TEXT("clangVersionRan"), bRanClang);
	Evidence->SetNumberField(TEXT("clangVersionReturnCode"), ClangReturnCode);
	Evidence->SetStringField(TEXT("clangVersionOutput"), ClangStdOut.Left(512));
	const TSharedRef<FJsonObject> Check = MakeShared<FJsonObject>();
	Check->SetStringField(TEXT("id"), TEXT("host.cpp_toolchain.available"));
	Check->SetStringField(TEXT("category"), TEXT("host"));
	Check->SetStringField(TEXT("status"), bHasClang ? TEXT("pass") : (bShouldBlock ? TEXT("error") : TEXT("warning")));
	Check->SetObjectField(TEXT("evidence"), Evidence);
	Check->SetStringField(TEXT("message"), bHasClang ? TEXT("Clang toolchain is available.") : TEXT("Clang toolchain was not detected."));
	Check->SetStringField(TEXT("fixSuggestion"), TEXT("Install LLVM/Clang and run the Unreal Engine Linux toolchain setup before compiling C++ project/plugin source."));
	Checks.Add(MakeShared<FJsonValueObject>(Check));
#endif
}

void AddHealthCheck(
	TArray<TSharedPtr<FJsonValue>>& Checks,
	const TCHAR* Id,
	const TCHAR* Category,
	const TCHAR* Status,
	const FString& Message,
	const FString& FixSuggestion = FString())
{
	const TSharedRef<FJsonObject> Check = MakeShared<FJsonObject>();
	Check->SetStringField(TEXT("id"), Id);
	Check->SetStringField(TEXT("category"), Category);
	Check->SetStringField(TEXT("status"), Status);
	Check->SetStringField(TEXT("message"), Message);

	if (!FixSuggestion.IsEmpty())
	{
		Check->SetStringField(TEXT("fixSuggestion"), FixSuggestion);
	}

	Checks.Add(MakeShared<FJsonValueObject>(Check));
}

void AddEngineVersionHealthCheck(TArray<TSharedPtr<FJsonValue>>& Checks)
{
	const FEngineVersion& EngineVersion = FEngineVersion::Current();
	const FPICOUnrealMCPVersionInfo MCPVersion = GetPICOUnrealMCPVersionInfo();
	const FPICOOpenXRRequirements PICORequirements = GetPICOOpenXRRequirements();
	FEngineVersion MCPDeclaredEngineVersion;
	const bool bMCPDeclaredVersionParsed =
		!MCPVersion.DeclaredEngineVersion.IsEmpty() &&
		FEngineVersion::Parse(MCPVersion.DeclaredEngineVersion, MCPDeclaredEngineVersion);
	FEngineVersion PICODeclaredEngineVersion;
	const bool bPICODeclaredVersionParsed =
		!PICORequirements.DeclaredEngineVersion.IsEmpty() &&
		FEngineVersion::Parse(PICORequirements.DeclaredEngineVersion, PICODeclaredEngineVersion);
	const bool bMCPVersionMatches =
		bMCPDeclaredVersionParsed &&
		EngineVersion.GetMajor() == MCPDeclaredEngineVersion.GetMajor() &&
		EngineVersion.GetMinor() == MCPDeclaredEngineVersion.GetMinor();
	const bool bPICOVersionMatches =
		!bPICODeclaredVersionParsed ||
		(EngineVersion.GetMajor() == PICODeclaredEngineVersion.GetMajor() &&
			EngineVersion.GetMinor() == PICODeclaredEngineVersion.GetMinor());
	const bool bHasMCPVersionError = !MCPVersion.bPluginFound || !bMCPDeclaredVersionParsed || !bMCPVersionMatches;
	const bool bHasPICOAlignmentWarning = !PICORequirements.bPluginFound || !bPICOVersionMatches;

	const TSharedRef<FJsonObject> Evidence = MakeShared<FJsonObject>();
	Evidence->SetStringField(TEXT("currentVersion"), EngineVersion.ToString());
	Evidence->SetNumberField(TEXT("major"), EngineVersion.GetMajor());
	Evidence->SetNumberField(TEXT("minor"), EngineVersion.GetMinor());
	Evidence->SetNumberField(TEXT("patch"), EngineVersion.GetPatch());
	Evidence->SetStringField(TEXT("picoUnrealMCPVersion"), MCPVersion.VersionName);
	Evidence->SetStringField(TEXT("picoUnrealMCPDeclaredEngineVersion"), MCPVersion.DeclaredEngineVersion);
	Evidence->SetStringField(TEXT("picoUnrealMCPDescriptor"), MCPVersion.DescriptorFile);
	Evidence->SetBoolField(TEXT("picoUnrealMCPDeclaredEngineVersionParsed"), bMCPDeclaredVersionParsed);
	Evidence->SetBoolField(TEXT("runningEngineMatchesPICOUnrealMCP"), bMCPVersionMatches);
	Evidence->SetStringField(TEXT("picoOpenXRVersion"), PICORequirements.VersionName);
	Evidence->SetStringField(TEXT("picoOpenXRDeclaredEngineVersion"), PICORequirements.DeclaredEngineVersion);
	Evidence->SetStringField(TEXT("picoOpenXRDescriptor"), PICORequirements.DescriptorFile);
	Evidence->SetBoolField(TEXT("picoOpenXRDeclaredEngineVersionParsed"), bPICODeclaredVersionParsed);
	Evidence->SetBoolField(TEXT("runningEngineMatchesPICOOpenXR"), bPICOVersionMatches);
	Evidence->SetStringField(TEXT("referencePolicy"), TEXT("Read PICOUnrealMCP's declared EngineVersion as the target engine generation, cross-check the running engine and PICOOpenXR descriptor, then inspect source/configuration from that matching running engine."));

	const TSharedRef<FJsonObject> Check = MakeShared<FJsonObject>();
	Check->SetStringField(TEXT("id"), TEXT("engine.version.supported"));
	Check->SetStringField(TEXT("category"), TEXT("engine"));
	Check->SetStringField(
		TEXT("status"),
		bHasMCPVersionError ? TEXT("error") : (bHasPICOAlignmentWarning ? TEXT("warning") : TEXT("pass")));
	Check->SetStringField(
		TEXT("message"),
		bHasMCPVersionError
			? FString::Printf(
				TEXT("Running engine %s does not match PICOUnrealMCP %s declared engine %s, or that declaration could not be read."),
				*EngineVersion.ToString(),
				*MCPVersion.VersionName,
				*MCPVersion.DeclaredEngineVersion)
			: (bHasPICOAlignmentWarning
				? FString::Printf(
					TEXT("PICOUnrealMCP targets the running engine, but PICOOpenXR %s declares engine %s. Verify the current PICOOpenXR source against this engine."),
					*PICORequirements.VersionName,
					*PICORequirements.DeclaredEngineVersion)
				: FString::Printf(
					TEXT("Running engine %s, PICOUnrealMCP %s, and PICOOpenXR %s are aligned by their descriptors."),
					*EngineVersion.ToString(),
					*MCPVersion.VersionName,
					*PICORequirements.VersionName)));
	Check->SetStringField(
		TEXT("fixSuggestion"),
		TEXT("Use the PICOUnrealMCP EngineVersion declaration to select the engine source baseline, then ensure the running engine and PICOOpenXR build target the same engine generation."));
	Check->SetObjectField(TEXT("evidence"), Evidence);
	Checks.Add(MakeShared<FJsonValueObject>(Check));
}

void AddEngineDistributionHealthCheck(TArray<TSharedPtr<FJsonValue>>& Checks)
{
	const bool bInstalledEngine = FApp::IsEngineInstalled();
	const FString InstalledBuildFile = FPaths::Combine(FPaths::RootDir(), TEXT("Engine/Build/InstalledBuild.txt"));

	const TSharedRef<FJsonObject> Evidence = MakeShared<FJsonObject>();
	Evidence->SetBoolField(TEXT("isInstalledEngine"), bInstalledEngine);
	Evidence->SetStringField(TEXT("distribution"), bInstalledEngine ? TEXT("InstalledBinary") : TEXT("SourceBuild"));
	Evidence->SetStringField(TEXT("rootDir"), FPaths::RootDir());
	Evidence->SetStringField(TEXT("engineDir"), FPaths::EngineDir());
	Evidence->SetStringField(TEXT("installedBuildMarker"), InstalledBuildFile);
	Evidence->SetBoolField(TEXT("installedBuildMarkerExists"), IFileManager::Get().FileExists(*InstalledBuildFile));

	const TSharedRef<FJsonObject> Check = MakeShared<FJsonObject>();
	Check->SetStringField(TEXT("id"), TEXT("engine.distribution"));
	Check->SetStringField(TEXT("category"), TEXT("engine"));
	Check->SetStringField(TEXT("status"), TEXT("info"));
	Check->SetObjectField(TEXT("evidence"), Evidence);

	if (bInstalledEngine)
	{
		Check->SetStringField(
			TEXT("message"),
			TEXT("The editor is running from an installed/binary Unreal Engine build, such as an Epic Launcher or installed build."));
		Check->SetStringField(
			TEXT("fixSuggestion"),
			TEXT("Engine source edits and engine plugin rebuild behavior are limited in installed builds. Prefer project-local PICOOpenXR customization, or use a source-built engine when modifying engine code."));
	}
	else
	{
		Check->SetStringField(TEXT("message"), TEXT("The editor is running from a source-built Unreal Engine tree."));
		Check->SetStringField(
			TEXT("fixSuggestion"),
			TEXT("Source-built engines are better suited for engine/plugin debugging and engine-level changes. Keep project plugin changes separate from engine changes when committing."));
	}

	Checks.Add(MakeShared<FJsonValueObject>(Check));
}

void AddAndroidTargetPlatformHealthCheck(TArray<TSharedPtr<FJsonValue>>& Checks)
{
	const bool bInstalledEngine = FApp::IsEngineInstalled();
	const FString AndroidBinaryDir = FPaths::Combine(FPaths::EngineDir(), TEXT("Binaries"), FPlatformProcess::GetBinariesSubdirectory(), TEXT("Android"));
	const FString AndroidTargetPlatformDll = FPaths::Combine(AndroidBinaryDir, TEXT("UnrealEditor-AndroidTargetPlatform.dll"));
	const FString AndroidTargetPlatformControlsDll = FPaths::Combine(AndroidBinaryDir, TEXT("UnrealEditor-AndroidTargetPlatformControls.dll"));
	const FString AndroidTargetPlatformSettingsDll = FPaths::Combine(AndroidBinaryDir, TEXT("UnrealEditor-AndroidTargetPlatformSettings.dll"));

	FModuleManager& ModuleManager = FModuleManager::Get();
	const bool bAndroidBinaryDirExists = IFileManager::Get().DirectoryExists(*AndroidBinaryDir);
	const bool bAndroidTargetPlatformDllExists = IFileManager::Get().FileExists(*AndroidTargetPlatformDll);
	const bool bAndroidTargetPlatformControlsDllExists = IFileManager::Get().FileExists(*AndroidTargetPlatformControlsDll);
	const bool bAndroidTargetPlatformSettingsDllExists = IFileManager::Get().FileExists(*AndroidTargetPlatformSettingsDll);
	const bool bAndroidTargetPlatformModuleExists = ModuleManager.ModuleExists(TEXT("AndroidTargetPlatform"));
	const bool bAndroidTargetPlatformControlsModuleExists = ModuleManager.ModuleExists(TEXT("AndroidTargetPlatformControls"));
	const bool bAndroidTargetPlatformSettingsModuleExists = ModuleManager.ModuleExists(TEXT("AndroidTargetPlatformSettings"));
	const bool bHasAndroidTargetPlatform =
		bAndroidBinaryDirExists &&
		(bAndroidTargetPlatformDllExists || bAndroidTargetPlatformModuleExists) &&
		(bAndroidTargetPlatformControlsDllExists || bAndroidTargetPlatformControlsModuleExists) &&
		(bAndroidTargetPlatformSettingsDllExists || bAndroidTargetPlatformSettingsModuleExists);

	const TSharedRef<FJsonObject> Evidence = MakeShared<FJsonObject>();
	Evidence->SetBoolField(TEXT("isInstalledEngine"), bInstalledEngine);
	Evidence->SetStringField(TEXT("androidBinaryDir"), AndroidBinaryDir);
	Evidence->SetBoolField(TEXT("androidBinaryDirExists"), bAndroidBinaryDirExists);
	Evidence->SetStringField(TEXT("androidTargetPlatformDll"), AndroidTargetPlatformDll);
	Evidence->SetBoolField(TEXT("androidTargetPlatformDllExists"), bAndroidTargetPlatformDllExists);
	Evidence->SetStringField(TEXT("androidTargetPlatformControlsDll"), AndroidTargetPlatformControlsDll);
	Evidence->SetBoolField(TEXT("androidTargetPlatformControlsDllExists"), bAndroidTargetPlatformControlsDllExists);
	Evidence->SetStringField(TEXT("androidTargetPlatformSettingsDll"), AndroidTargetPlatformSettingsDll);
	Evidence->SetBoolField(TEXT("androidTargetPlatformSettingsDllExists"), bAndroidTargetPlatformSettingsDllExists);
	Evidence->SetBoolField(TEXT("androidTargetPlatformModuleExists"), bAndroidTargetPlatformModuleExists);
	Evidence->SetBoolField(TEXT("androidTargetPlatformControlsModuleExists"), bAndroidTargetPlatformControlsModuleExists);
	Evidence->SetBoolField(TEXT("androidTargetPlatformSettingsModuleExists"), bAndroidTargetPlatformSettingsModuleExists);

	const TSharedRef<FJsonObject> Check = MakeShared<FJsonObject>();
	Check->SetStringField(TEXT("id"), TEXT("engine.android_target_platform.installed"));
	Check->SetStringField(TEXT("category"), TEXT("engine"));
	Check->SetObjectField(TEXT("evidence"), Evidence);

	if (bHasAndroidTargetPlatform)
	{
		Check->SetStringField(TEXT("status"), TEXT("pass"));
		Check->SetStringField(TEXT("message"), TEXT("Android Target Platform support is installed for this Unreal Engine."));
	}
	else if (bInstalledEngine)
	{
		Check->SetStringField(TEXT("status"), TEXT("error"));
		Check->SetStringField(TEXT("message"), TEXT("Android Target Platform support is missing from this installed/binary Unreal Engine."));
		Check->SetStringField(
			TEXT("fixSuggestion"),
			TEXT("Open Epic Launcher > Unreal Engine installation options and enable Target Platforms > Android, then apply the engine installation update."));
	}
	else
	{
		Check->SetStringField(TEXT("status"), TEXT("warning"));
		Check->SetStringField(TEXT("message"), TEXT("Android Target Platform binaries were not found in this source-built Unreal Engine tree."));
		Check->SetStringField(
			TEXT("fixSuggestion"),
			TEXT("Build the Android target platform modules for this source engine before packaging or deploying PICO Android builds."));
	}

	Checks.Add(MakeShared<FJsonValueObject>(Check));
}

void AddPluginHealthCheck(
	TArray<TSharedPtr<FJsonValue>>& Checks,
	const TCHAR* PluginName,
	const TCHAR* Id,
	const TCHAR* Category,
	const TCHAR* MissingStatus,
	const TCHAR* DisabledStatus,
	const FString& MissingFix,
	const FString& DisabledFix)
{
	const TSharedPtr<IPlugin> Plugin = FindPlugin(PluginName);
	if (!Plugin.IsValid())
	{
		AddHealthCheck(
			Checks,
			Id,
			Category,
			MissingStatus,
			FString::Printf(TEXT("%s plugin was not found."), PluginName),
			MissingFix);
		return;
	}

	if (!Plugin->IsEnabled())
	{
		AddHealthCheck(
			Checks,
			Id,
			Category,
			DisabledStatus,
			FString::Printf(TEXT("%s plugin is installed but not enabled."), PluginName),
			DisabledFix);
		return;
	}

	AddHealthCheck(
		Checks,
		Id,
		Category,
		TEXT("pass"),
		FString::Printf(TEXT("%s plugin is enabled."), PluginName));
}

void AddPICOOpenXRLocationHealthCheck(TArray<TSharedPtr<FJsonValue>>& Checks)
{
	const TSharedPtr<IPlugin> Plugin = FindPlugin(TEXT("PICOOpenXR"));
	if (!Plugin.IsValid())
	{
		AddHealthCheck(
			Checks,
			TEXT("plugin.pico_openxr.location"),
			TEXT("plugin"),
			TEXT("error"),
			TEXT("PICOOpenXR plugin location cannot be determined because the plugin was not found."),
			TEXT("Install PICOOpenXR either as an engine Marketplace/Fab plugin or as a project plugin under <Project>/Plugins."));
		return;
	}

	const EPluginType PluginType = Plugin->GetType();
	const FString BaseDir = Plugin->GetBaseDir();
	const FString TypeString = PluginTypeToString(PluginType);
	const bool bCPlusPlusProject = IsCPlusPlusProject();

	const TSharedRef<FJsonObject> Evidence = MakeShared<FJsonObject>();
	Evidence->SetStringField(TEXT("type"), TypeString);
	Evidence->SetStringField(TEXT("baseDir"), BaseDir);
	Evidence->SetStringField(TEXT("descriptorFile"), Plugin->GetDescriptorFileName());
	Evidence->SetBoolField(TEXT("isCPlusPlusProject"), bCPlusPlusProject);

	const bool bProjectPlugin = PluginType == EPluginType::Project;
	const bool bEngineOrFabPlugin = PluginType == EPluginType::Engine || PluginType == EPluginType::Enterprise;

	const TSharedRef<FJsonObject> Check = MakeShared<FJsonObject>();
	Check->SetStringField(TEXT("id"), TEXT("plugin.pico_openxr.location"));
	Check->SetStringField(TEXT("category"), TEXT("plugin"));
	Check->SetObjectField(TEXT("evidence"), Evidence);

	if (bProjectPlugin)
	{
		Check->SetStringField(TEXT("status"), TEXT("pass"));
		Check->SetStringField(TEXT("message"), TEXT("PICOOpenXR is installed as a project plugin. Local source edits can be rebuilt with the project."));
		Check->SetStringField(
			TEXT("fixSuggestion"),
			bCPlusPlusProject
				? TEXT("For C++ projects, rebuild from the code IDE, UBT, or Live Coding after editing plugin source. If stale binaries persist, delete the plugin Binaries and Intermediate directories, then trigger Live Coding or a project rebuild.")
				: TEXT("For Blueprint-only projects with the editor open, delete the plugin Binaries and Intermediate directories, then accept the editor compile prompt or trigger Live Coding. If the editor is closed, reopen the project to trigger plugin rebuild."));
	}
	else if (bEngineOrFabPlugin)
	{
		Check->SetStringField(TEXT("status"), TEXT("info"));
		Check->SetStringField(
			TEXT("message"),
			FString::Printf(TEXT("PICOOpenXR is installed as an %s plugin. Fab/Marketplace engine plugins are usually precompiled and local source edits may not rebuild automatically."), *TypeString));
		Check->SetStringField(
			TEXT("fixSuggestion"),
			TEXT("For custom PICOOpenXR source edits, copy the plugin from the engine plugin directory into <Project>/Plugins/PICOOpenXR, then rebuild as a project plugin."));
	}
	else
	{
		Check->SetStringField(TEXT("status"), TEXT("info"));
		Check->SetStringField(
			TEXT("message"),
			FString::Printf(TEXT("PICOOpenXR is installed as a %s plugin. Verify how this location participates in your build workflow."), *TypeString));
		Check->SetStringField(
			TEXT("fixSuggestion"),
			TEXT("If editing plugin source, confirm the plugin binary is rebuilt by the project or move the plugin into <Project>/Plugins."));
	}

	Checks.Add(MakeShared<FJsonValueObject>(Check));
}

void AddModuleHealthCheck(
	TArray<TSharedPtr<FJsonValue>>& Checks,
	const TCHAR* ModuleName,
	const TCHAR* Id,
	const TCHAR* Category,
	bool bRequired)
{
	FModuleManager& ModuleManager = FModuleManager::Get();
	const FName ModuleFName(ModuleName);

	if (!ModuleManager.ModuleExists(ModuleName))
	{
		AddHealthCheck(
			Checks,
			Id,
			Category,
			bRequired ? TEXT("error") : TEXT("warning"),
			FString::Printf(TEXT("%s module was not found."), ModuleName),
			TEXT("Rebuild the project and verify the PICOOpenXR plugin descriptor includes this module."));
		return;
	}

	if (!ModuleManager.IsModuleLoaded(ModuleFName))
	{
		AddHealthCheck(
			Checks,
			Id,
			Category,
			bRequired ? TEXT("error") : TEXT("warning"),
			FString::Printf(TEXT("%s module exists but is not loaded in the editor."), ModuleName),
			TEXT("Restart the editor after rebuilding the plugin. If this persists, inspect the module startup log."));
		return;
	}

	AddHealthCheck(
		Checks,
		Id,
		Category,
		TEXT("pass"),
		FString::Printf(TEXT("%s module is loaded."), ModuleName));
}

bool GetConfigStringValue(const TCHAR* Section, const TCHAR* Key, const FString& IniFile, FString& OutValue)
{
	OutValue.Reset();
	return GConfig && GConfig->GetString(Section, Key, OutValue, IniFile);
}

bool GetConfigBoolValue(const TCHAR* Section, const TCHAR* Key, const FString& IniFile, bool& bOutValue)
{
	bOutValue = false;
	return GConfig && GConfig->GetBool(Section, Key, bOutValue, IniFile);
}

bool GetConfigIntValue(const TCHAR* Section, const TCHAR* Key, const FString& IniFile, int32& OutValue)
{
	OutValue = 0;
	return GConfig && GConfig->GetInt(Section, Key, OutValue, IniFile);
}

void AddConfigBoolEqualsHealthCheck(
	TArray<TSharedPtr<FJsonValue>>& Checks,
	const TCHAR* Section,
	const TCHAR* Key,
	const FString& IniFile,
	const TCHAR* Id,
	const TCHAR* Category,
	bool bExpectedValue,
	const TCHAR* MissingStatus,
	const TCHAR* MismatchStatus,
	const FString& PassMessage,
	const FString& MissingMessage,
	const FString& MismatchMessage,
	const FString& FixSuggestion)
{
	bool bValue = false;
	if (!GetConfigBoolValue(Section, Key, IniFile, bValue))
	{
		AddHealthCheck(Checks, Id, Category, MissingStatus, MissingMessage, FixSuggestion);
		return;
	}

	if (bValue != bExpectedValue)
	{
		AddHealthCheck(Checks, Id, Category, MismatchStatus, MismatchMessage, FixSuggestion);
		return;
	}

	AddHealthCheck(Checks, Id, Category, TEXT("pass"), PassMessage);
}

void AddConfigIntEqualsHealthCheck(
	TArray<TSharedPtr<FJsonValue>>& Checks,
	const TCHAR* Section,
	const TCHAR* Key,
	const FString& IniFile,
	const TCHAR* Id,
	const TCHAR* Category,
	int32 ExpectedValue,
	const TCHAR* MissingStatus,
	const TCHAR* MismatchStatus,
	const FString& PassMessage,
	const FString& MissingMessage,
	const FString& MismatchMessage,
	const FString& FixSuggestion)
{
	int32 Value = 0;
	if (!GetConfigIntValue(Section, Key, IniFile, Value))
	{
		AddHealthCheck(Checks, Id, Category, MissingStatus, MissingMessage, FixSuggestion);
		return;
	}

	if (Value != ExpectedValue)
	{
		AddHealthCheck(Checks, Id, Category, MismatchStatus, MismatchMessage, FixSuggestion);
		return;
	}

	AddHealthCheck(Checks, Id, Category, TEXT("pass"), PassMessage);
}

void AddCVarBoolHealthCheck(
	TArray<TSharedPtr<FJsonValue>>& Checks,
	const TCHAR* CVarName,
	const TCHAR* Id,
	const TCHAR* Category,
	bool bExpectedValue,
	const TCHAR* MissingStatus,
	const TCHAR* MismatchStatus,
	const FString& MissingMessage,
	const FString& MismatchMessage,
	const FString& FixSuggestion)
{
	IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(CVarName);
	if (!CVar)
	{
		AddHealthCheck(Checks, Id, Category, MissingStatus, MissingMessage, FixSuggestion);
		return;
	}

	const bool bValue = CVar->GetBool();
	if (bValue != bExpectedValue)
	{
		AddHealthCheck(Checks, Id, Category, MismatchStatus, MismatchMessage, FixSuggestion);
		return;
	}

	AddHealthCheck(
		Checks,
		Id,
		Category,
		TEXT("pass"),
		FString::Printf(TEXT("%s is set to %s."), CVarName, bValue ? TEXT("true") : TEXT("false")));
}

void CountHealthStatuses(const TArray<TSharedPtr<FJsonValue>>& Checks, int32& OutPassCount, int32& OutInfoCount, int32& OutWarningCount, int32& OutErrorCount)
{
	OutPassCount = 0;
	OutInfoCount = 0;
	OutWarningCount = 0;
	OutErrorCount = 0;

	for (const TSharedPtr<FJsonValue>& CheckValue : Checks)
	{
		const TSharedPtr<FJsonObject> Check = CheckValue.IsValid() ? CheckValue->AsObject() : nullptr;
		if (!Check.IsValid())
		{
			continue;
		}

		const FString Status = Check->GetStringField(TEXT("status"));
		if (Status == TEXT("error"))
		{
			++OutErrorCount;
		}
		else if (Status == TEXT("warning"))
		{
			++OutWarningCount;
		}
		else if (Status == TEXT("info"))
		{
			++OutInfoCount;
		}
		else if (Status == TEXT("pass"))
		{
			++OutPassCount;
		}
	}
}

TSharedRef<FJsonObject> BuildPhase1ReadinessSummary(const TArray<TSharedPtr<FJsonValue>>& Checks)
{
	TArray<TSharedPtr<FJsonValue>> BlockingChecks;
	TArray<TSharedPtr<FJsonValue>> NonBlockingWarnings;

	for (const TSharedPtr<FJsonValue>& CheckValue : Checks)
	{
		const TSharedPtr<FJsonObject> Check = CheckValue.IsValid() ? CheckValue->AsObject() : nullptr;
		if (!Check.IsValid())
		{
			continue;
		}

		const FString Status = Check->GetStringField(TEXT("status"));
		const FString Id = Check->GetStringField(TEXT("id"));

		if (Status == TEXT("error"))
		{
			BlockingChecks.Add(MakeStringJsonValue(Id));
		}
		else if (Status == TEXT("warning"))
		{
			NonBlockingWarnings.Add(MakeStringJsonValue(Id));
		}
	}

	const bool bAndroidApkPackagingReady = BlockingChecks.Num() == 0;
	const TSharedRef<FJsonObject> Readiness = MakeShared<FJsonObject>();
	Readiness->SetStringField(TEXT("phase"), TEXT("phase1_android_apk_packaging"));
	Readiness->SetStringField(TEXT("goal"), TEXT("After diagnosis and approved low-risk fixes, the project should be able to package a baseline Android APK for PICO OpenXR."));
	Readiness->SetBoolField(TEXT("androidApkPackagingReady"), bAndroidApkPackagingReady);
	Readiness->SetBoolField(TEXT("basicPICOOpenXRRuntimeExpected"), bAndroidApkPackagingReady);
	Readiness->SetStringField(
		TEXT("status"),
		bAndroidApkPackagingReady ? (NonBlockingWarnings.Num() > 0 ? TEXT("readyWithWarnings") : TEXT("ready")) : TEXT("blocked"));
	Readiness->SetNumberField(TEXT("blockingCheckCount"), BlockingChecks.Num());
	Readiness->SetNumberField(TEXT("nonBlockingWarningCount"), NonBlockingWarnings.Num());
	Readiness->SetArrayField(TEXT("blockingChecks"), BlockingChecks);
	Readiness->SetArrayField(TEXT("nonBlockingWarnings"), NonBlockingWarnings);
	Readiness->SetStringField(
		TEXT("scope"),
		TEXT("Covers existing projects, new projects, and VR template projects through Android Target Platform, host C++ toolchain when needed, Android SDK/NDK/JDK, core plugins, Android packaging, and baseline mobile XR rendering settings."));
	Readiness->SetStringField(
		TEXT("outOfScope"),
		TEXT("Does not prove device install, launch, runtime permissions, logcat health, store signing, or feature-specific PICO capabilities such as passthrough, MR, hand tracking, eye tracking, anchors, or spatial mesh."));
	Readiness->SetStringField(
		TEXT("warningPolicy"),
		TEXT("Warnings remain visible for product identity, distribution signing, optional plugins, or recommended quality settings, but only error checks block phase-1 APK packaging readiness."));
	return Readiness;
}

FString GetOptionalStringField(const TSharedPtr<FJsonObject>& Object, const TCHAR* FieldName)
{
	if (!Object.IsValid())
	{
		return FString();
	}

	FString Value;
	Object->TryGetStringField(FieldName, Value);
	return Value;
}

void SetMCPReconnectAfterRestartFields(const TSharedRef<FJsonObject>& Object, bool bRequiresEditorRestart)
{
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

void SetFixPlanBaseFields(
	const TSharedRef<FJsonObject>& Action,
	const FString& FixKind,
	bool bAutoFixable,
	const FString& RiskLevel,
	const FString& ActionText,
	bool bRequiresEditorRestart = false,
	bool bRequiresProjectReload = false)
{
	Action->SetStringField(TEXT("fixKind"), FixKind);
	Action->SetBoolField(TEXT("autoFixable"), bAutoFixable);
	Action->SetStringField(TEXT("riskLevel"), RiskLevel);
	Action->SetStringField(TEXT("action"), ActionText);
	Action->SetBoolField(TEXT("requiresEditorRestart"), bRequiresEditorRestart);
	Action->SetBoolField(TEXT("requiresProjectReload"), bRequiresProjectReload);
	SetMCPReconnectAfterRestartFields(Action, bRequiresEditorRestart);
}

void SetConfigBoolTarget(
	const TSharedRef<FJsonObject>& Action,
	const FString& IniFileName,
	const TCHAR* Section,
	const TCHAR* Key,
	bool bExpectedValue)
{
	Action->SetStringField(TEXT("configIni"), IniFileName);
	Action->SetStringField(TEXT("configSection"), Section);
	Action->SetStringField(TEXT("configKey"), Key);
	Action->SetBoolField(TEXT("expectedValue"), bExpectedValue);
}

void SetConfigIntTarget(
	const TSharedRef<FJsonObject>& Action,
	const FString& IniFileName,
	const TCHAR* Section,
	const TCHAR* Key,
	int32 ExpectedValue)
{
	Action->SetStringField(TEXT("configIni"), IniFileName);
	Action->SetStringField(TEXT("configSection"), Section);
	Action->SetStringField(TEXT("configKey"), Key);
	Action->SetNumberField(TEXT("expectedValue"), ExpectedValue);
}

TSharedRef<FJsonObject> MakeFixPlanAction(const TSharedPtr<FJsonObject>& Check)
{
	static const TCHAR* AndroidSection = TEXT("/Script/AndroidRuntimeSettings.AndroidRuntimeSettings");
	static const TCHAR* RendererSection = TEXT("/Script/Engine.RendererSettings");

	const FString Id = GetOptionalStringField(Check, TEXT("id"));
	const FString Category = GetOptionalStringField(Check, TEXT("category"));
	const FString Status = GetOptionalStringField(Check, TEXT("status"));

	const TSharedRef<FJsonObject> Action = MakeShared<FJsonObject>();
	Action->SetStringField(TEXT("checkId"), Id);
	Action->SetStringField(TEXT("category"), Category);
	Action->SetStringField(TEXT("sourceStatus"), Status);
	Action->SetStringField(TEXT("message"), GetOptionalStringField(Check, TEXT("message")));
	Action->SetStringField(TEXT("fixSuggestion"), GetOptionalStringField(Check, TEXT("fixSuggestion")));

	if (Id == TEXT("engine.version.supported"))
	{
		SetFixPlanBaseFields(Action, TEXT("manual"), false, TEXT("high"), TEXT("Align the current PICOOpenXR build with the running engine, or rebuild the project-local plugin source against that engine."));
		Action->SetStringField(TEXT("reasonNotAutoFixable"), TEXT("Engine and plugin version selection changes the build environment and cannot be safely automated from project config."));
	}
	else if (Id == TEXT("android.package_for_meta_quest.enabled"))
	{
		SetFixPlanBaseFields(Action, TEXT("manual"), false, TEXT("low"), TEXT("Optionally enable Meta Quest packaging only when the same APK intentionally targets Meta Quest."));
		SetConfigBoolTarget(Action, TEXT("GEngineIni"), AndroidSection, TEXT("bPackageForMetaQuest"), true);
		Action->SetStringField(TEXT("reasonNotAutoFixable"), TEXT("This setting is not required by PICO OpenXR and adds Meta/Oculus-specific manifest behavior."));
	}
	else if (Id == TEXT("android.package_for_openxr_immersive.enabled"))
	{
		SetFixPlanBaseFields(Action, TEXT("config"), true, TEXT("low"), TEXT("Enable Android OpenXR Immersive packaging so the APK receives OpenXR immersive manifest/runtime behavior."));
		SetConfigBoolTarget(Action, TEXT("GEngineIni"), AndroidSection, TEXT("bPackageForOpenXRImmersive"), true);
	}
	else if (Id == TEXT("android.arm64.enabled"))
	{
		SetFixPlanBaseFields(Action, TEXT("config"), true, TEXT("low"), TEXT("Enable arm64-v8a Android builds for PICO devices."));
		SetConfigBoolTarget(Action, TEXT("GEngineIni"), AndroidSection, TEXT("bBuildForArm64"), true);
	}
	else if (Id == TEXT("android.pico_api_minimums"))
	{
		SetFixPlanBaseFields(Action, TEXT("config"), true, TEXT("low"), TEXT("Apply the Android API minimums parsed from the current PICOOpenXR plugin through ApplyAndroidPackagingBaseline."));
	}
	else if (Id == TEXT("android.x8664.disabled"))
	{
		SetFixPlanBaseFields(Action, TEXT("config"), true, TEXT("low"), TEXT("Disable Android x86_64 builds for the PICO arm64 device path."));
		SetConfigBoolTarget(Action, TEXT("GEngineIni"), AndroidSection, TEXT("bBuildForX8664"), false);
	}
	else if (Id == TEXT("android.vulkan.enabled"))
	{
		SetFixPlanBaseFields(Action, TEXT("config"), true, TEXT("low"), TEXT("Enable Vulkan support for PICO OpenXR Android rendering."));
		SetConfigBoolTarget(Action, TEXT("GEngineIni"), AndroidSection, TEXT("bSupportsVulkan"), true);
	}
	else if (Id == TEXT("android.opengl_es31.disabled"))
	{
		SetFixPlanBaseFields(Action, TEXT("config"), true, TEXT("low"), TEXT("Disable OpenGL ES 3.1 Android builds for the PICO Vulkan path."));
		SetConfigBoolTarget(Action, TEXT("GEngineIni"), AndroidSection, TEXT("bBuildForES31"), false);
	}
	else if (Id == TEXT("render.mobile_multiview.enabled"))
	{
		SetFixPlanBaseFields(Action, TEXT("manual"), false, TEXT("low"), TEXT("Enable Mobile Multi-View for PICO mobile XR rendering."));
		SetConfigBoolTarget(Action, TEXT("GEngineIni"), RendererSection, TEXT("vr.MobileMultiView"), true);
		Action->SetStringField(TEXT("reasonNotAutoFixable"), TEXT("No explicit mobile rendering baseline write tool exists yet."));
	}
	else if (Id == TEXT("render.mobile_hdr.disabled"))
	{
		SetFixPlanBaseFields(Action, TEXT("manual"), false, TEXT("low"), TEXT("Disable Mobile HDR for the recommended Mobile Forward PICO XR path."));
		SetConfigBoolTarget(Action, TEXT("GEngineIni"), RendererSection, TEXT("r.MobileHDR"), false);
		Action->SetStringField(TEXT("reasonNotAutoFixable"), TEXT("No explicit mobile rendering baseline write tool exists yet."));
	}
	else if (Id == TEXT("render.mobile_antialiasing.msaa"))
	{
		SetFixPlanBaseFields(Action, TEXT("manual"), false, TEXT("low"), TEXT("Set the mobile anti-aliasing method to MSAA."));
		SetConfigIntTarget(Action, TEXT("GEngineIni"), RendererSection, TEXT("r.Mobile.AntiAliasing"), 3);
		Action->SetStringField(TEXT("reasonNotAutoFixable"), TEXT("No explicit mobile rendering baseline write tool exists yet."));
	}
	else if (Id == TEXT("render.msaa_sample_count.4x"))
	{
		SetFixPlanBaseFields(Action, TEXT("manual"), false, TEXT("low"), TEXT("Set MSAA sample count to the recommended 4x value."));
		SetConfigIntTarget(Action, TEXT("GEngineIni"), RendererSection, TEXT("r.MSAACount"), 4);
		Action->SetStringField(TEXT("reasonNotAutoFixable"), TEXT("No explicit mobile rendering baseline write tool exists yet."));
	}
	else if (Id == TEXT("android.package_name.configured"))
	{
		SetFixPlanBaseFields(Action, TEXT("manual"), false, TEXT("medium"), TEXT("Choose the final application id with the project owner, then set Project Settings > Android > Package Name."));
		Action->SetStringField(TEXT("reasonNotAutoFixable"), TEXT("The final Android package name is a product identity decision and should not be guessed by an automated tool."));
	}
	else if (Id == TEXT("android.distribution_signing.configured"))
	{
		SetFixPlanBaseFields(Action, TEXT("manual"), false, TEXT("medium"), TEXT("Configure Android KeyStore and KeyAlias before enabling distribution builds."));
		Action->SetStringField(TEXT("reasonNotAutoFixable"), TEXT("Signing credentials are project-owned secrets and must be supplied by the developer."));
	}
	else if (Id == TEXT("host.cpp_toolchain.available") || Id == TEXT("engine.android_target_platform.installed") ||
		Id == TEXT("android.sdk_paths.configured") || Id == TEXT("android.sdk_components.installed"))
	{
		SetFixPlanBaseFields(Action, TEXT("external"), false, TEXT("medium"), TEXT("Resolve the external engine, Visual Studio, or Android SDK installation issue outside Unreal project config."));
		Action->SetStringField(TEXT("reasonNotAutoFixable"), TEXT("This check depends on external software installation or global machine state."));
	}
	else if (Id == TEXT("plugin.model_context_protocol.enabled") || Id == TEXT("plugin.all_toolsets.enabled") ||
		Id == TEXT("plugin.toolset_registry.enabled"))
	{
		SetFixPlanBaseFields(Action, TEXT("manual"), false, TEXT("medium"), TEXT("Enable the required Unreal MCP / Toolsets plugin in the editor plugin browser, then restart the editor."), true);
		Action->SetStringField(TEXT("reasonNotAutoFixable"), TEXT("Plugin enablement changes editor startup state and should be confirmed by the developer."));
	}
	else if (Id == TEXT("plugin.pico_openxr.enabled") || Id == TEXT("plugin.openxr.enabled") ||
		Id == TEXT("plugin.procedural_mesh_component.enabled") || Id == TEXT("plugin.android_permission.enabled") ||
		Id == TEXT("plugin.pico_controller.enabled") || Id == TEXT("plugin.live_link.enabled"))
	{
		SetFixPlanBaseFields(Action, TEXT("manual"), false, TEXT("medium"), TEXT("Enable the required Unreal plugin in the editor plugin browser, then restart the editor."), true);
		Action->SetStringField(TEXT("reasonNotAutoFixable"), TEXT("Plugin enablement changes editor startup state and should be confirmed by the developer."));
	}
	else if (Id == TEXT("plugin.pico_openxr.location"))
	{
		SetFixPlanBaseFields(Action, TEXT("manual"), false, TEXT("medium"), TEXT("Decide whether to keep the plugin in its current location or move it to the project Plugins directory for source customization."));
		Action->SetStringField(TEXT("reasonNotAutoFixable"), TEXT("Moving plugin source changes project layout and should be an explicit developer decision."));
	}
	else
	{
		SetFixPlanBaseFields(Action, TEXT("unsupported"), false, TEXT("unknown"), TEXT("No structured fix plan exists for this check yet. Use the message and fixSuggestion fields as manual guidance."));
		Action->SetStringField(TEXT("reasonNotAutoFixable"), TEXT("This check has not been classified for automated planning yet."));
	}

	return Action;
}
} // namespace

FString UPICOOpenXRDiagnosticToolset::GetPICOMCPCapabilities()
{
	TArray<TSharedPtr<FJsonValue>> CommonRequests;
	CommonRequests.Add(MakeCapabilityPromptValue(
		TEXT("Show me what PICO MCP can do."),
		TEXT("Call GetPICOMCPCapabilities and summarize the capability index.")));
	CommonRequests.Add(MakeCapabilityPromptValue(
		TEXT("Check whether this project can package a PICO Android APK."),
		TEXT("Call GetProjectHealthCheck, then GetProjectHealthFixPlan if warnings or errors exist.")));
	CommonRequests.Add(MakeCapabilityPromptValue(
		TEXT("Configure the PICO Android environment for the current Unreal Engine."),
		TEXT("Call GetAndroidEnvironmentReport, then GetAndroidToolchainFixPlan.")));
	CommonRequests.Add(MakeCapabilityPromptValue(
		TEXT("Why does my PICO APK fail to package?"),
		TEXT("Start with GetProjectHealthCheck and route Android SDK issues to the Android toolchain toolset.")));
	CommonRequests.Add(MakeCapabilityPromptValue(
		TEXT("Preview and fix the baseline PICO Android packaging configuration."),
		TEXT("Call ApplyAndroidPackagingBaseline with bDryRun=true first; use bDryRun=false only after explicit approval.")));
	CommonRequests.Add(MakeCapabilityPromptValue(
		TEXT("Help me quickly test every PICO controller button."),
		TEXT("Call ApplyPICOControllerInputTestSetup with bDryRun=true first; use bDryRun=false only after explicit approval.")));
	CommonRequests.Add(MakeCapabilityPromptValue(
		TEXT("How do I recover when Unreal MCP disconnects in Trae?"),
		TEXT("Verify the Unreal MCP server first; if the server is healthy, reconnect the Unreal MCP client in Trae settings, then verify with list_toolsets.")));
	CommonRequests.Add(MakeCapabilityPromptValue(
		TEXT("Help me handle an editor restart when one is required."),
		TEXT("Call ShowEditorRestartNotification to ask the developer through Unreal's native UI, or RequestEditorRestart after explicit approval.")));
	CommonRequests.Add(MakeCapabilityPromptValue(
		TEXT("UBT reports that Live Coding is active. Help me compile the current changes."),
		TEXT("Call GetLiveCodingStatus first, then CompileWithLiveCoding with bDryRun=true before requesting an approved compile.")));
	CommonRequests.Add(MakeCapabilityPromptValue(
		TEXT("Temporarily disable MCP server auto-start before packaging with the editor open."),
		TEXT("Call GetMCPServerAutoStartStatus, then dry-run SetMCPServerAutoStart(false) before disabling auto-start for packaging.")));
	CommonRequests.Add(MakeCapabilityPromptValue(
		TEXT("Package an Android APK through MCP."),
		TEXT("Call PICOUnrealBuildToolset.GetUnrealBuildAutomationPlan with Operation=PackageAndroidApk, then RunUnrealBuildAutomation after explicit approval.")));
	CommonRequests.Add(MakeCapabilityPromptValue(
		TEXT("Install the APK on a device and collect recent logcat output."),
		TEXT("Call PICOAndroidDeviceToolset.GetAndroidDeviceReport, GetPackagedApkInstallPlan, InstallPackagedApkAndLaunch, then GetRecentLogcat.")));
	CommonRequests.Add(MakeCapabilityPromptValue(
		TEXT("Start an Android Unreal Insights trace."),
		TEXT("Call PICOAndroidDeviceToolset.StartAndroidInsightsTrace with bDryRun=true first; execute only after explicit approval.")));

	TArray<TSharedPtr<FJsonValue>> Tools;
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOOpenXRDiagnosticToolset"),
		TEXT("GetPICOMCPCapabilities"),
		TEXT("CLI --help style capability index for developers and AI agents."),
		false,
		TEXT("Use when the user asks what PICO MCP can do or how to start.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOOpenXRDiagnosticToolset"),
		TEXT("GetProjectHealthCheck"),
		TEXT("Phase-1 PICO OpenXR Android APK packaging readiness check."),
		false,
		TEXT("Use as the first diagnostic call for existing projects, new projects, and VR templates.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOOpenXRDiagnosticToolset"),
		TEXT("GetProjectHealthFixPlan"),
		TEXT("Read-only action plan for warnings and errors reported by GetProjectHealthCheck."),
		false,
		TEXT("Use after health check reports warning or error checks.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOOpenXRDiagnosticToolset"),
		TEXT("GetPluginStatus"),
		TEXT("Plugin metadata and enablement state for PICO/OpenXR/MCP dependencies."),
		false,
		TEXT("Use when plugin enablement, plugin location, or MCP visibility is unclear.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOOpenXRDiagnosticToolset"),
		TEXT("GetModuleStatus"),
		TEXT("Loaded/existing state for PICO OpenXR runtime, editor, and MCP modules."),
		false,
		TEXT("Use after rebuilds, editor restarts, or module load failures.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOOpenXRDiagnosticToolset"),
		TEXT("GetCVarSnapshot"),
		TEXT("Snapshot of PICO/OpenXR-related CVars for rendering and feature diagnostics."),
		false,
		TEXT("Use before reasoning about alpha, passthrough, spatial container, hand tracking, FFR, or ETFR CVars.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOOpenXRDiagnosticToolset"),
		TEXT("GetFBFoveationSnapshot"),
		TEXT("Configured generator selection, startup level, Android Device Profile, and live FFR CVars."),
		false,
		TEXT("Use before diagnosing or changing PICO Android FB foveation configuration.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOOpenXRDiagnosticToolset"),
		TEXT("GetAndroidConfigSnapshot"),
		TEXT("Selected Android packaging/signing/runtime settings relevant to PICO builds."),
		false,
		TEXT("Use when diagnosing package name, signing, Vulkan, arm64, Meta, or OpenXR immersive settings.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOOpenXRAndroidToolchainToolset"),
		TEXT("GetAndroidEnvironmentReport"),
		TEXT("Detailed UE Android SDK/NDK/JDK/adb/sdkmanager environment report."),
		false,
		TEXT("Use when Android Studio, SDK, NDK, Java, adb, or environment variables may be broken.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOOpenXRAndroidToolchainToolset"),
		TEXT("GetAndroidToolchainFixPlan"),
		TEXT("Read-only repair plan for Android toolchain components required by the current Unreal Engine."),
		false,
		TEXT("Use after GetAndroidEnvironmentReport reports needsSetup.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOOpenXRAndroidToolchainToolset"),
		TEXT("ApplyUnrealAndroidSdkSettings"),
		TEXT("Bind Unreal Android SDK settings to a known-good SDK, NDK, and Java path."),
		true,
		TEXT("Use bDryRun=true first; use bDryRun=false only after explicit user approval and valid paths.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOOpenXRProjectConfigToolset"),
		TEXT("ApplyAndroidPackagingBaseline"),
		TEXT("Preview or apply low-risk Android packaging baseline settings for PICO OpenXR."),
		true,
		TEXT("Use bDryRun=true first; use bDryRun=false only after explicit user approval.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOOpenXRControllerInputToolset"),
		TEXT("ApplyPICOControllerInputTestSetup"),
		TEXT("Preview or create a default PICO controller IMC, InputActions, Default Mapping Context entry, and logging VR Pawn for fresh projects."),
		true,
		TEXT("Use when a developer wants to quickly smoke-test PICO controller buttons, touches, triggers, grips, and thumbsticks with Enhanced Input.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOEditorLifecycleToolset"),
		TEXT("ShowEditorRestartNotification"),
		TEXT("Show Unreal Editor's native restart-required notification."),
		false,
		TEXT("Use when a change requires editor restart but the developer should decide when to restart.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOEditorLifecycleToolset"),
		TEXT("RequestEditorRestart"),
		TEXT("Request an Unreal Editor restart through the editor's native restart path."),
		false,
		TEXT("Use bDryRun=true first; use bDryRun=false only after explicit approval. After restart, pause MCP calls until the developer confirms the MCP client has been reconnected, then verify tool discovery.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOEditorLifecycleToolset"),
		TEXT("GetLiveCodingStatus"),
		TEXT("Report Unreal Live Coding availability, session state, and compile readiness."),
		false,
		TEXT("Use before triggering editor-side Live Coding compilation or when UBT reports Live Coding is active.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOEditorLifecycleToolset"),
		TEXT("CompileWithLiveCoding"),
		TEXT("Trigger Unreal Live Coding compilation through ILiveCodingModule from the current editor process."),
		false,
		TEXT("Use bDryRun=true first; use bDryRun=false only after explicit approval. New modules or reflected type changes may still require editor restart or full UBT build.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOEditorLifecycleToolset"),
		TEXT("GetMCPServerAutoStartStatus"),
		TEXT("Report Unreal MCP server auto-start settings, command-line start overrides, and current server runtime state."),
		false,
		TEXT("Use before editor-open packaging or when diagnosing MCP server auto-start collisions on port 8000.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOEditorLifecycleToolset"),
		TEXT("SetMCPServerAutoStart"),
		TEXT("Enable or disable Unreal MCP server auto-start without stopping the current MCP server."),
		true,
		TEXT("Use bDryRun=true first; use bDryRun=false only after explicit approval. Disable before editor-open packaging and re-enable afterward if automatic startup is desired.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOUnrealBuildToolset"),
		TEXT("GetUnrealBuildAutomationPlan"),
		TEXT("Resolve the command plan for Android ASTC APK packaging."),
		false,
		TEXT("Use before running PackageAndroidApk so the developer can inspect paths, arguments, and expected artifacts.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOUnrealBuildToolset"),
		TEXT("RunUnrealBuildAutomation"),
		TEXT("Start or dry-run Android ASTC APK packaging through a non-blocking UAT process."),
		true,
		TEXT("Use bDryRun=true first; after starting, poll GetUnrealBuildAutomationStatus and use CancelUnrealBuildAutomation when cancellation is required.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOUnrealBuildToolset"),
		TEXT("GetUnrealBuildAutomationStatus"),
		TEXT("Return process state, accumulated output, exit code, and artifact state for the current or most recent UAT run."),
		false,
		TEXT("Poll after RunUnrealBuildAutomation starts a background UAT process.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOUnrealBuildToolset"),
		TEXT("CancelUnrealBuildAutomation"),
		TEXT("Terminate the active UAT process and its child process tree."),
		true,
		TEXT("Use when the developer explicitly asks to cancel an active MCP-started packaging run.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOAndroidDeviceToolset"),
		TEXT("GetAndroidDeviceReport"),
		TEXT("Report adb path and connected Android devices."),
		false,
		TEXT("Use before install, launch, logcat, or trace operations.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOAndroidDeviceToolset"),
		TEXT("GetPackagedApkInstallPlan"),
		TEXT("Find Unreal-generated Android install scripts and parse the package name."),
		false,
		TEXT("Use after PackageAndroidApk and before installing to a device.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOAndroidDeviceToolset"),
		TEXT("InstallPackagedApkAndLaunch"),
		TEXT("Install the packaged APK using Unreal's generated install script, clear logcat, and launch the app."),
		true,
		TEXT("Use bDryRun=true first; pass DeviceSerial explicitly when multiple adb devices are connected.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOAndroidDeviceToolset"),
		TEXT("GetRecentLogcat"),
		TEXT("Return a bounded recent adb logcat snapshot."),
		false,
		TEXT("Use after launching the app to inspect runtime logs without starting a long-running stream.")));
	Tools.Add(MakeCapabilityToolValue(
		TEXT("PICOUnrealMCP.PICOAndroidDeviceToolset"),
		TEXT("StartAndroidInsightsTrace"),
		TEXT("Configure the trace adb reverse port, start UnrealTraceServer and UnrealInsights, and pass trace arguments through the Android launch intent."),
		true,
		TEXT("Use bDryRun=true first; execute only after explicit approval because it changes adb reverse state and force-stops the package.")));

	TArray<TSharedPtr<FJsonValue>> RecommendedFlow;
	RecommendedFlow.Add(MakeStringJsonValue(TEXT("Start with GetPICOMCPCapabilities when the user asks what is available.")));
	RecommendedFlow.Add(MakeStringJsonValue(TEXT("For project setup questions, call GetProjectHealthCheck before feature-specific tools.")));
	RecommendedFlow.Add(MakeStringJsonValue(TEXT("For Android SDK/toolchain questions, call GetAndroidEnvironmentReport before suggesting installation or config changes.")));
	RecommendedFlow.Add(MakeStringJsonValue(TEXT("For fresh-project PICO controller input smoke tests, dry-run ApplyPICOControllerInputTestSetup before creating assets under /Game/PICOUnrealMCP.")));
	RecommendedFlow.Add(MakeStringJsonValue(TEXT("For write operations, always dry-run first and require explicit user approval before bDryRun=false.")));
	RecommendedFlow.Add(MakeStringJsonValue(TEXT("Prefer built-in Unreal MCP / All Toolsets capabilities when they already cover the general Unreal editor task.")));
	RecommendedFlow.Add(MakeStringJsonValue(TEXT("When an approved operation requires an editor restart, prefer PICOEditorLifecycleToolset over process-level restart scripts.")));
	RecommendedFlow.Add(MakeStringJsonValue(TEXT("When UBT refuses to build because Live Coding is active, call GetLiveCodingStatus and then dry-run CompileWithLiveCoding; use the approved compile path only for editor iteration, not as a substitute for clean full builds.")));
	RecommendedFlow.Add(MakeStringJsonValue(TEXT("Before Android packaging with the editor open, call GetMCPServerAutoStartStatus. If auto-start is enabled, dry-run SetMCPServerAutoStart(false), apply after approval, package, then re-enable auto-start if the developer wants future editor launches to start MCP automatically.")));
	RecommendedFlow.Add(MakeStringJsonValue(TEXT("For MCP-driven Android APK packaging, call PICOUnrealBuildToolset.GetUnrealBuildAutomationPlan before RunUnrealBuildAutomation, and keep normal test output under <ProjectDir>/Android_ASTC.")));
	RecommendedFlow.Add(MakeStringJsonValue(TEXT("For device validation, call GetAndroidDeviceReport before install/logcat/trace tools. If multiple devices are connected, ask the developer which DeviceSerial to use.")));
	RecommendedFlow.Add(MakeStringJsonValue(TEXT("If an AI client loses the unreal-mcp connection after an editor restart, verify the editor-side server first. If the server is healthy but the client cannot call list_toolsets, ask the developer to reconnect the Unreal MCP client connection; in Trae, use Trae settings to reconnect MCP.")));

	TArray<TSharedPtr<FJsonValue>> OutOfScope;
	OutOfScope.Add(MakeStringJsonValue(TEXT("Continuous log streaming is not implemented; GetRecentLogcat returns bounded snapshots instead.")));
	OutOfScope.Add(MakeStringJsonValue(TEXT("Feature-specific PICO setup such as passthrough, anchors, spatial mesh, and performance capture will be added as separate workflows.")));
	OutOfScope.Add(MakeStringJsonValue(TEXT("Secrets such as Android signing keys are never auto-generated or guessed.")));

	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetNumberField(TEXT("schemaVersion"), 1);
	Result->SetStringField(TEXT("toolset"), TEXT("PICOUnrealMCP.PICOOpenXRDiagnosticToolset"));
	Result->SetStringField(TEXT("tool"), TEXT("GetPICOMCPCapabilities"));
	Result->SetStringField(TEXT("purpose"), TEXT("Developer-facing help entry for PICO OpenXR MCP capabilities."));
	Result->SetBoolField(TEXT("containsWriteOperations"), false);
	Result->SetArrayField(TEXT("commonRequests"), CommonRequests);
	Result->SetArrayField(TEXT("tools"), Tools);
	Result->SetArrayField(TEXT("recommendedFlow"), RecommendedFlow);
	Result->SetArrayField(TEXT("outOfScope"), OutOfScope);
	return JsonToString(Result);
}

FString UPICOOpenXRDiagnosticToolset::GetPluginStatus()
{
	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetObjectField(TEXT("PICOOpenXR"), PluginToJson(TEXT("PICOOpenXR")));
	Result->SetObjectField(TEXT("OpenXR"), PluginToJson(TEXT("OpenXR")));
	Result->SetObjectField(TEXT("ProceduralMeshComponent"), PluginToJson(TEXT("ProceduralMeshComponent")));
	Result->SetObjectField(TEXT("AndroidPermission"), PluginToJson(TEXT("AndroidPermission")));
	Result->SetObjectField(TEXT("LiveLink"), PluginToJson(TEXT("LiveLink")));
	Result->SetObjectField(TEXT("PICOController"), PluginToJson(TEXT("PICOController")));
	Result->SetObjectField(TEXT("ModelContextProtocol"), PluginToJson(TEXT("ModelContextProtocol")));
	Result->SetObjectField(TEXT("AllToolsets"), PluginToJson(TEXT("AllToolsets")));
	Result->SetObjectField(TEXT("ToolsetRegistry"), PluginToJson(TEXT("ToolsetRegistry")));
	return JsonToString(Result);
}

FString UPICOOpenXRDiagnosticToolset::GetProjectHealthCheck()
{
	static const TCHAR* PackagingSection = TEXT("/Script/UnrealEd.ProjectPackagingSettings");
	static const TCHAR* AndroidSection = TEXT("/Script/AndroidRuntimeSettings.AndroidRuntimeSettings");
	static const TCHAR* RendererSection = TEXT("/Script/Engine.RendererSettings");
	static const TCHAR* PICORenderSettingsSection = TEXT("/Script/PICOOpenXRPortal.PICO_RenderSettings");

	TArray<TSharedPtr<FJsonValue>> Checks;

	AddEngineVersionHealthCheck(Checks);
	AddEngineDistributionHealthCheck(Checks);
	AddAndroidTargetPlatformHealthCheck(Checks);
	AddAndroidSdkExpectedVersionsHealthCheck(Checks);
	AddAndroidSdkPathsHealthCheck(Checks);
	AddAndroidSdkSettingsConflictHealthCheck(Checks);
	AddAndroidSdkApiLevelHealthCheck(Checks);
	AddAndroidSdkComponentsHealthCheck(Checks);
	AddPICOAndroidApiMinimumHealthCheck(Checks);
	AddProjectTypeHealthCheck(Checks);
	AddCppToolchainHealthCheck(Checks);

	AddPluginHealthCheck(
		Checks,
		TEXT("PICOOpenXR"),
		TEXT("plugin.pico_openxr.enabled"),
		TEXT("plugin"),
		TEXT("error"),
		TEXT("error"),
		TEXT("Install or restore the PICOOpenXR plugin in the project."),
		TEXT("Enable the PICOOpenXR plugin and restart the editor."));

	AddPICOOpenXRLocationHealthCheck(Checks);

	AddPluginHealthCheck(
		Checks,
		TEXT("OpenXR"),
		TEXT("plugin.openxr.enabled"),
		TEXT("plugin"),
		TEXT("error"),
		TEXT("error"),
		TEXT("Install or restore the engine OpenXR plugin."),
		TEXT("Enable the OpenXR plugin and restart the editor."));

	AddPluginHealthCheck(
		Checks,
		TEXT("ProceduralMeshComponent"),
		TEXT("plugin.procedural_mesh_component.enabled"),
		TEXT("plugin"),
		TEXT("warning"),
		TEXT("warning"),
		TEXT("Install or restore the ProceduralMeshComponent plugin used by PICO MR mesh workflows."),
		TEXT("Enable ProceduralMeshComponent when using PICO spatial mesh or procedural mesh workflows."));

	AddPluginHealthCheck(
		Checks,
		TEXT("AndroidPermission"),
		TEXT("plugin.android_permission.enabled"),
		TEXT("plugin"),
		TEXT("warning"),
		TEXT("warning"),
		TEXT("Install or restore the AndroidPermission plugin if Android runtime permissions are needed."),
		TEXT("Enable AndroidPermission when using Android permission-gated PICO features."));

	AddPluginHealthCheck(
		Checks,
		TEXT("PICOController"),
		TEXT("plugin.pico_controller.enabled"),
		TEXT("plugin"),
		TEXT("warning"),
		TEXT("warning"),
		TEXT("Install or restore the PICOController plugin if controller input support is needed."),
		TEXT("Enable PICOController when using PICO controller input workflows."));

	AddPluginHealthCheck(
		Checks,
		TEXT("LiveLink"),
		TEXT("plugin.live_link.enabled"),
		TEXT("plugin"),
		TEXT("info"),
		TEXT("warning"),
		TEXT("Install or restore the LiveLink plugin if movement, face, or body tracking streaming workflows are needed."),
		TEXT("Enable LiveLink when using PICO movement or tracking workflows that depend on LiveLink."));

	AddPluginHealthCheck(
		Checks,
		TEXT("ModelContextProtocol"),
		TEXT("plugin.model_context_protocol.enabled"),
		TEXT("mcp"),
		TEXT("error"),
		TEXT("error"),
		TEXT("Enable the Unreal MCP plugin for editor-side MCP server access."),
		TEXT("Enable Unreal MCP / ModelContextProtocol and restart the editor."));

	AddPluginHealthCheck(
		Checks,
		TEXT("AllToolsets"),
		TEXT("plugin.all_toolsets.enabled"),
		TEXT("mcp"),
		TEXT("error"),
		TEXT("error"),
		TEXT("Enable the All Toolsets plugin so Unreal MCP can expose the editor toolset surface expected by the PICO MCP workflow."),
		TEXT("Enable All Toolsets and restart the editor."));

	AddPluginHealthCheck(
		Checks,
		TEXT("ToolsetRegistry"),
		TEXT("plugin.toolset_registry.enabled"),
		TEXT("mcp"),
		TEXT("error"),
		TEXT("error"),
		TEXT("Enable the ToolsetRegistry plugin for Unreal MCP tool discovery."),
		TEXT("Enable ToolsetRegistry and restart the editor."));

	AddModuleHealthCheck(Checks, TEXT("PICOOpenXRHMD"), TEXT("module.pico_openxr_hmd.loaded"), TEXT("module"), true);
	AddModuleHealthCheck(Checks, TEXT("PICOOpenXRInput"), TEXT("module.pico_openxr_input.loaded"), TEXT("module"), true);
	AddModuleHealthCheck(Checks, TEXT("PICOOpenXRRuntimeSettings"), TEXT("module.pico_openxr_runtime_settings.loaded"), TEXT("module"), true);
	AddModuleHealthCheck(Checks, TEXT("PICOUnrealMCP"), TEXT("module.pico_unreal_mcp.loaded"), TEXT("mcp"), true);
	AddModuleHealthCheck(Checks, TEXT("PICOOpenXRMovement"), TEXT("module.pico_openxr_movement.loaded"), TEXT("module"), false);
	AddModuleHealthCheck(Checks, TEXT("PICOOpenXRMR"), TEXT("module.pico_openxr_mr.loaded"), TEXT("module"), false);
	AddModuleHealthCheck(Checks, TEXT("PICOOpenXRHandTracking"), TEXT("module.pico_openxr_hand_tracking.loaded"), TEXT("module"), false);
	AddModuleHealthCheck(Checks, TEXT("PICOOpenXRPassthrough"), TEXT("module.pico_openxr_passthrough.loaded"), TEXT("module"), false);

	FString PackageName;
	if (!GetConfigStringValue(AndroidSection, TEXT("PackageName"), GEngineIni, PackageName) || PackageName.IsEmpty())
	{
		AddHealthCheck(
			Checks,
			TEXT("android.package_name.configured"),
			TEXT("android"),
			TEXT("warning"),
			TEXT("Android package name is not configured."),
			TEXT("Set Project Settings > Android > Package Name before device deployment."));
	}
	else if (PackageName.Contains(TEXT("[PROJECT]")))
	{
		AddHealthCheck(
			Checks,
			TEXT("android.package_name.configured"),
			TEXT("android"),
			TEXT("warning"),
			FString::Printf(TEXT("Android package name still contains a template token: %s."), *PackageName),
			TEXT("Replace [PROJECT] with the final application id before sharing builds."));
	}
	else
	{
		AddHealthCheck(
			Checks,
			TEXT("android.package_name.configured"),
			TEXT("android"),
			TEXT("pass"),
			FString::Printf(TEXT("Android package name is configured as %s."), *PackageName));
	}

	bool bPackageForMetaQuest = false;
	const bool bPackageForMetaQuestFound = GetConfigBoolValue(AndroidSection, TEXT("bPackageForMetaQuest"), GEngineIni, bPackageForMetaQuest);
	AddHealthCheck(
		Checks,
		TEXT("android.package_for_meta_quest.enabled"),
		TEXT("android"),
		TEXT("info"),
		bPackageForMetaQuestFound && bPackageForMetaQuest
			? TEXT("Meta Quest packaging is enabled. Keep it only when the APK intentionally targets both PICO and Meta Quest.")
			: TEXT("Meta Quest packaging is disabled or unset. This is valid for a PICO-only OpenXR APK."),
		TEXT("Optional: enable Package for Meta Quest devices only for a deliberate multi-runtime APK; it is not required by PICO OpenXR."));

	AddConfigBoolEqualsHealthCheck(
		Checks,
		AndroidSection,
		TEXT("bPackageForOpenXRImmersive"),
		GEngineIni,
		TEXT("android.package_for_openxr_immersive.enabled"),
		TEXT("android"),
		true,
		TEXT("error"),
		TEXT("error"),
		TEXT("Android OpenXR Immersive packaging is enabled."),
		TEXT("Android OpenXR Immersive packaging was not found."),
		TEXT("Android OpenXR Immersive packaging is disabled."),
		TEXT("Enable Project Settings > Android > Package for Android OpenXR so the APK receives the OpenXR immersive manifest/runtime behavior."));

	bool bBuildForArm64 = false;
	if (!GetConfigBoolValue(AndroidSection, TEXT("bBuildForArm64"), GEngineIni, bBuildForArm64))
	{
		AddHealthCheck(
			Checks,
			TEXT("android.arm64.enabled"),
			TEXT("android"),
			TEXT("warning"),
			TEXT("Android arm64 setting was not found."),
			TEXT("Enable arm64 Android builds for PICO devices."));
	}
	else if (!bBuildForArm64)
	{
		AddHealthCheck(
			Checks,
			TEXT("android.arm64.enabled"),
			TEXT("android"),
			TEXT("error"),
			TEXT("Android arm64 builds are disabled."),
			TEXT("Enable arm64 Android builds for PICO devices."));
	}
	else
	{
		AddHealthCheck(Checks, TEXT("android.arm64.enabled"), TEXT("android"), TEXT("pass"), TEXT("Android arm64-v8a builds are enabled."));
	}

	AddConfigBoolEqualsHealthCheck(
		Checks,
		AndroidSection,
		TEXT("bBuildForX8664"),
		GEngineIni,
		TEXT("android.x8664.disabled"),
		TEXT("android"),
		false,
		TEXT("info"),
		TEXT("warning"),
		TEXT("Android x86_64 builds are disabled."),
		TEXT("Android x86_64 build setting was not found."),
		TEXT("Android x86_64 builds are enabled. PICO Android packaging should target arm64-v8a."),
		TEXT("Disable x86_64 Android builds and keep arm64-v8a enabled for PICO devices."));

	bool bSupportsVulkan = false;
	if (!GetConfigBoolValue(AndroidSection, TEXT("bSupportsVulkan"), GEngineIni, bSupportsVulkan))
	{
		AddHealthCheck(
			Checks,
			TEXT("android.vulkan.enabled"),
			TEXT("android"),
			TEXT("error"),
			TEXT("Android Vulkan support setting was not found."),
			TEXT("Enable Vulkan for PICO OpenXR Android rendering."));
	}
	else if (!bSupportsVulkan)
	{
		AddHealthCheck(
			Checks,
			TEXT("android.vulkan.enabled"),
			TEXT("android"),
			TEXT("error"),
			TEXT("Android Vulkan support is disabled."),
			TEXT("Enable Vulkan for PICO OpenXR Android rendering."));
	}
	else
	{
		AddHealthCheck(Checks, TEXT("android.vulkan.enabled"), TEXT("android"), TEXT("pass"), TEXT("Android Vulkan support is enabled."));
	}

	AddConfigBoolEqualsHealthCheck(
		Checks,
		AndroidSection,
		TEXT("bBuildForES31"),
		GEngineIni,
		TEXT("android.opengl_es31.disabled"),
		TEXT("android"),
		false,
		TEXT("warning"),
		TEXT("error"),
		TEXT("Android OpenGL ES 3.1 builds are disabled."),
		TEXT("Android OpenGL ES 3.1 build setting was not found."),
		TEXT("Android OpenGL ES 3.1 builds are enabled. PICO OpenXR Android packaging should use Vulkan, not OpenGL ES."),
		TEXT("Disable Support OpenGL ES 3.1 and keep Support Vulkan enabled for PICO OpenXR Android builds."));

	bool bForDistribution = false;
	const bool bForDistributionFound = GetConfigBoolValue(PackagingSection, TEXT("ForDistribution"), GGameIni, bForDistribution);

	FString KeyStore;
	FString KeyAlias;
	const bool bKeyStoreFound = GetConfigStringValue(AndroidSection, TEXT("KeyStore"), GEngineIni, KeyStore) && !KeyStore.IsEmpty();
	const bool bKeyAliasFound = GetConfigStringValue(AndroidSection, TEXT("KeyAlias"), GEngineIni, KeyAlias) && !KeyAlias.IsEmpty();

	if (bForDistributionFound && bForDistribution && (!bKeyStoreFound || !bKeyAliasFound))
	{
		AddHealthCheck(
			Checks,
			TEXT("android.distribution_signing.configured"),
			TEXT("android"),
			TEXT("error"),
			TEXT("ForDistribution is enabled but Android signing settings are incomplete."),
			TEXT("Configure KeyStore and KeyAlias before running distribution builds."));
	}
	else if (!bKeyStoreFound || !bKeyAliasFound)
	{
		AddHealthCheck(
			Checks,
			TEXT("android.distribution_signing.configured"),
			TEXT("android"),
			TEXT("info"),
			TEXT("Android distribution signing is not fully configured."),
			TEXT("Configure KeyStore and KeyAlias before enabling ForDistribution."));
	}
	else
	{
		AddHealthCheck(
			Checks,
			TEXT("android.distribution_signing.configured"),
			TEXT("android"),
			TEXT("pass"),
			TEXT("Android signing settings are configured."));
	}

	AddConfigBoolEqualsHealthCheck(
		Checks,
		RendererSection,
		TEXT("vr.MobileMultiView"),
		GEngineIni,
		TEXT("render.mobile_multiview.enabled"),
		TEXT("render"),
		true,
		TEXT("error"),
		TEXT("error"),
		TEXT("Mobile Multi-View is enabled."),
		TEXT("Mobile Multi-View setting was not found."),
		TEXT("Mobile Multi-View is disabled."),
		TEXT("Enable Project Settings > Rendering > VR > Mobile Multi-View for PICO mobile XR rendering."));

	AddConfigIntEqualsHealthCheck(
		Checks,
		RendererSection,
		TEXT("r.Mobile.ShadingPath"),
		GEngineIni,
		TEXT("render.mobile_shading_path.forward"),
		TEXT("render"),
		0,
		TEXT("warning"),
		TEXT("warning"),
		TEXT("Mobile Forward shading is selected."),
		TEXT("Mobile shading path setting was not found."),
		TEXT("Mobile Forward shading is not selected."),
		TEXT("Use Mobile Forward shading as the preferred PICO mobile XR rendering path unless the project has a specific deferred rendering requirement."));

	AddConfigBoolEqualsHealthCheck(
		Checks,
		RendererSection,
		TEXT("r.MobileHDR"),
		GEngineIni,
		TEXT("render.mobile_hdr.disabled"),
		TEXT("render"),
		false,
		TEXT("warning"),
		TEXT("warning"),
		TEXT("Mobile HDR is disabled."),
		TEXT("Mobile HDR setting was not found."),
		TEXT("Mobile HDR is enabled. Forward mobile XR rendering should usually keep Mobile HDR disabled for performance and stereoscopic optimizations."),
		TEXT("Disable Project Settings > Rendering > VR > Mobile HDR when using the recommended Mobile Forward PICO XR path."));

	AddConfigIntEqualsHealthCheck(
		Checks,
		RendererSection,
		TEXT("r.Mobile.AntiAliasing"),
		GEngineIni,
		TEXT("render.mobile_antialiasing.msaa"),
		TEXT("render"),
		3,
		TEXT("warning"),
		TEXT("warning"),
		TEXT("Mobile anti-aliasing is set to MSAA."),
		TEXT("Mobile anti-aliasing setting was not found."),
		TEXT("Mobile anti-aliasing is not set to MSAA."),
		TEXT("Set Project Settings > Rendering > Mobile > Anti-Aliasing Method to MSAA for the recommended PICO Mobile Forward path."));

	int32 MSAASampleCount = 0;
	const bool bMSAAConfiguredInRenderer = GetConfigIntValue(RendererSection, TEXT("r.MSAACount"), GEngineIni, MSAASampleCount);
	if (!bMSAAConfiguredInRenderer)
	{
		GetConfigIntValue(PICORenderSettingsSection, TEXT("r.MSAACount"), GEngineIni, MSAASampleCount);
	}

	if (MSAASampleCount == 4)
	{
		AddHealthCheck(Checks, TEXT("render.msaa_sample_count.4x"), TEXT("render"), TEXT("pass"), TEXT("MSAA sample count is set to 4x."));
	}
	else if (MSAASampleCount > 0)
	{
		AddHealthCheck(
			Checks,
			TEXT("render.msaa_sample_count.4x"),
			TEXT("render"),
			TEXT("warning"),
			FString::Printf(TEXT("MSAA sample count is set to %d instead of the recommended 4x."), MSAASampleCount),
			TEXT("Set r.MSAACount=4 for the recommended PICO Mobile Forward rendering path."));
	}
	else
	{
		AddHealthCheck(
			Checks,
			TEXT("render.msaa_sample_count.4x"),
			TEXT("render"),
			TEXT("warning"),
			TEXT("MSAA sample count was not found in RendererSettings or PICO render settings."),
			TEXT("Set r.MSAACount=4 for the recommended PICO Mobile Forward rendering path."));
	}

	AddCVarBoolHealthCheck(
		Checks,
		TEXT("r.PostProcessing.PropagateAlpha"),
		TEXT("render.post_processing_propagate_alpha.enabled"),
		TEXT("render"),
		true,
		TEXT("info"),
		TEXT("warning"),
		TEXT("r.PostProcessing.PropagateAlpha CVar was not found."),
		TEXT("r.PostProcessing.PropagateAlpha is disabled. The post-processing chain will not preserve scene alpha for passthrough composition."),
		TEXT("Set r.PostProcessing.PropagateAlpha=True when using PICO passthrough or spatial container alpha workflows."));

	AddCVarBoolHealthCheck(
		Checks,
		TEXT("r.Mobile.PropagateAlpha"),
		TEXT("render.mobile_propagate_alpha.enabled"),
		TEXT("render"),
		true,
		TEXT("info"),
		TEXT("warning"),
		TEXT("r.Mobile.PropagateAlpha CVar was not found."),
		TEXT("r.Mobile.PropagateAlpha is disabled. Passthrough and alpha-based composition workflows may not behave correctly."),
		TEXT("Set r.Mobile.PropagateAlpha=True when using PICO passthrough or spatial container alpha workflows."));

	AddCVarBoolHealthCheck(
		Checks,
		TEXT("xr.OpenXRInvertAlpha"),
		TEXT("render.openxr_invert_alpha.enabled"),
		TEXT("render"),
		true,
		TEXT("info"),
		TEXT("warning"),
		TEXT("xr.OpenXRInvertAlpha CVar was not found."),
		TEXT("xr.OpenXRInvertAlpha is disabled. PICO alpha composition workflows may require inversion."),
		TEXT("Set xr.OpenXRInvertAlpha=True when using PICO passthrough or spatial container alpha workflows."));

	IConsoleVariable* SpatialContainerCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("xr.OpenXRSpatialContainer"));
	AddHealthCheck(
		Checks,
		TEXT("feature.spatial_container.cvar_available"),
		TEXT("feature"),
		SpatialContainerCVar ? TEXT("pass") : TEXT("info"),
		SpatialContainerCVar ? TEXT("Spatial Container CVar is available.") : TEXT("Spatial Container CVar is not registered in this editor session."),
		TEXT("This is only required when developing PICO spatial container features."));

	int32 PassCount = 0;
	int32 InfoCount = 0;
	int32 WarningCount = 0;
	int32 ErrorCount = 0;
	CountHealthStatuses(Checks, PassCount, InfoCount, WarningCount, ErrorCount);

	const FString OverallStatus = ErrorCount > 0 ? TEXT("error") : (WarningCount > 0 ? TEXT("warning") : TEXT("pass"));

	const TSharedRef<FJsonObject> Summary = MakeShared<FJsonObject>();
	Summary->SetStringField(TEXT("status"), OverallStatus);
	Summary->SetNumberField(TEXT("passCount"), PassCount);
	Summary->SetNumberField(TEXT("infoCount"), InfoCount);
	Summary->SetNumberField(TEXT("warningCount"), WarningCount);
	Summary->SetNumberField(TEXT("errorCount"), ErrorCount);
	Summary->SetNumberField(TEXT("checkCount"), Checks.Num());
	Summary->SetObjectField(TEXT("phase1Readiness"), BuildPhase1ReadinessSummary(Checks));

	TArray<TSharedPtr<FJsonValue>> RecommendedNextActions;
	if (ErrorCount > 0)
	{
		RecommendedNextActions.Add(MakeShared<FJsonValueString>(TEXT("Fix error checks before packaging or running on a PICO device.")));
	}
	if (WarningCount > 0)
	{
		RecommendedNextActions.Add(MakeShared<FJsonValueString>(TEXT("Review warning checks with the project owner to decide which settings are required for this workflow.")));
	}
	RecommendedNextActions.Add(MakeShared<FJsonValueString>(TEXT("Use feature-specific MCP skills after the baseline project health is understood.")));

	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetNumberField(TEXT("schemaVersion"), 1);
	Result->SetStringField(TEXT("toolset"), TEXT("PICOUnrealMCP.PICOOpenXRDiagnosticToolset"));
	Result->SetObjectField(TEXT("summary"), Summary);
	Result->SetArrayField(TEXT("checks"), Checks);
	Result->SetArrayField(TEXT("recommendedNextActions"), RecommendedNextActions);
	return JsonToString(Result);
}

FString UPICOOpenXRDiagnosticToolset::GetProjectHealthFixPlan()
{
	const FString HealthCheckJson = GetProjectHealthCheck();
	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetNumberField(TEXT("schemaVersion"), 1);
	Result->SetStringField(TEXT("toolset"), TEXT("PICOUnrealMCP.PICOOpenXRDiagnosticToolset"));
	Result->SetStringField(TEXT("sourceTool"), TEXT("GetProjectHealthCheck"));
	Result->SetBoolField(TEXT("containsWriteOperations"), false);

	TSharedPtr<FJsonObject> HealthCheck;
	const TSharedRef<TJsonReader<TCHAR>> Reader = TJsonReaderFactory<TCHAR>::Create(HealthCheckJson);
	if (!FJsonSerializer::Deserialize(Reader, HealthCheck) || !HealthCheck.IsValid())
	{
		Result->SetStringField(TEXT("status"), TEXT("error"));
		Result->SetStringField(TEXT("message"), TEXT("Failed to parse GetProjectHealthCheck output."));
		return JsonToString(Result);
	}

	const TArray<TSharedPtr<FJsonValue>>* Checks = nullptr;
	HealthCheck->TryGetArrayField(TEXT("checks"), Checks);

	TArray<TSharedPtr<FJsonValue>> Actions;
	int32 AutoFixableCount = 0;
	int32 ManualCount = 0;
	int32 ExternalCount = 0;
	int32 UnsupportedCount = 0;

	if (Checks)
	{
		for (const TSharedPtr<FJsonValue>& CheckValue : *Checks)
		{
			const TSharedPtr<FJsonObject> Check = CheckValue.IsValid() ? CheckValue->AsObject() : nullptr;
			if (!Check.IsValid())
			{
				continue;
			}

			const FString Status = GetOptionalStringField(Check, TEXT("status"));
			if (Status != TEXT("warning") && Status != TEXT("error"))
			{
				continue;
			}

			const TSharedRef<FJsonObject> Action = MakeFixPlanAction(Check);
			const FString FixKind = GetOptionalStringField(Action, TEXT("fixKind"));
			if (Action->GetBoolField(TEXT("autoFixable")))
			{
				++AutoFixableCount;
			}
			else if (FixKind == TEXT("manual"))
			{
				++ManualCount;
			}
			else if (FixKind == TEXT("external"))
			{
				++ExternalCount;
			}
			else
			{
				++UnsupportedCount;
			}

			Actions.Add(MakeShared<FJsonValueObject>(Action));
		}
	}

	const TSharedRef<FJsonObject> Summary = MakeShared<FJsonObject>();
	Summary->SetNumberField(TEXT("actionCount"), Actions.Num());
	Summary->SetNumberField(TEXT("autoFixableCount"), AutoFixableCount);
	Summary->SetNumberField(TEXT("manualCount"), ManualCount);
	Summary->SetNumberField(TEXT("externalCount"), ExternalCount);
	Summary->SetNumberField(TEXT("unsupportedCount"), UnsupportedCount);
	Summary->SetStringField(TEXT("status"), Actions.Num() == 0 ? TEXT("pass") : (AutoFixableCount > 0 ? TEXT("actionable") : TEXT("manual")));

	TArray<TSharedPtr<FJsonValue>> RecommendedOrder;
	RecommendedOrder.Add(MakeStringJsonValue(TEXT("Review this fix plan with the developer before running any future write operation.")));
	RecommendedOrder.Add(MakeStringJsonValue(TEXT("Apply low-risk config fixes only through explicit write tools after approval.")));
	RecommendedOrder.Add(MakeStringJsonValue(TEXT("Resolve manual identity, signing, or external installation tasks outside automated config fixes.")));
	RecommendedOrder.Add(MakeStringJsonValue(TEXT("Run GetProjectHealthCheck again after each change batch.")));

	Result->SetStringField(TEXT("status"), Summary->GetStringField(TEXT("status")));
	Result->SetObjectField(TEXT("healthSummary"), HealthCheck->GetObjectField(TEXT("summary")));
	Result->SetObjectField(TEXT("fixSummary"), Summary);
	Result->SetArrayField(TEXT("actions"), Actions);
	Result->SetArrayField(TEXT("recommendedOrder"), RecommendedOrder);
	return JsonToString(Result);
}

FString UPICOOpenXRDiagnosticToolset::GetModuleStatus()
{
	static const TCHAR* ModuleNames[] = {
		TEXT("PICOOpenXRHMD"),
		TEXT("PICOOpenXRInput"),
		TEXT("PICOOpenXRMovement"),
		TEXT("PICOOpenXRMR"),
		TEXT("PICOOpenXRHandTracking"),
		TEXT("PICOOpenXRHandInteraction"),
		TEXT("PICOOpenXRPassthrough"),
		TEXT("PICOOpenXRRuntimeSettings"),
		TEXT("PICOOpenXREditor"),
		TEXT("PICOOpenXRPortal"),
		TEXT("PICOUnrealMCP")
	};

	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	FModuleManager& ModuleManager = FModuleManager::Get();

	for (const TCHAR* ModuleName : ModuleNames)
	{
		const FName ModuleFName(ModuleName);
		const TSharedRef<FJsonObject> ModuleJson = MakeShared<FJsonObject>();
		ModuleJson->SetBoolField(TEXT("exists"), ModuleManager.ModuleExists(ModuleName));
		ModuleJson->SetBoolField(TEXT("loaded"), ModuleManager.IsModuleLoaded(ModuleFName));
		Result->SetObjectField(ModuleName, ModuleJson);
	}

	return JsonToString(Result);
}

FString UPICOOpenXRDiagnosticToolset::GetCVarSnapshot()
{
	static const TCHAR* CVarNames[] = {
		TEXT("xr.OpenXRSpatialContainer"),
		TEXT("xr.OpenXRSpatialContainerVolumeClip"),
		TEXT("xr.OpenXRInvertAlpha"),
		TEXT("r.PostProcessing.PropagateAlpha"),
		TEXT("r.Mobile.PropagateAlpha"),
		TEXT("vr.PixelDensity"),
		TEXT("xr.OpenXRFBFoveationLevel"),
		TEXT("xr.OpenXRFBFoveationDynamic"),
		TEXT("xr.OpenXRFBFoveationVerticalOffset"),
		TEXT("xr.PICO.FBFoveationLevel"),
		TEXT("xr.OpenXRMetaEyeTrackedFoveation"),
		TEXT("r.VRS.Enable"),
		TEXT("r.Vulkan.VRSFormat"),
		TEXT("r.Vulkan.AllowFDMOffset"),
		TEXT("xr.OpenXRHandTracking"),
		TEXT("xr.OpenXRHandTrackingSupport")
	};

	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();

	for (const TCHAR* CVarName : CVarNames)
	{
		Result->SetObjectField(CVarName, CVarToJson(CVarName));
	}

	return JsonToString(Result);
}

FString UPICOOpenXRDiagnosticToolset::GetFBFoveationSnapshot()
{
	static const TCHAR* PICORuntimeSettingsSection = TEXT("/Script/PICOOpenXRRuntimeSettings.PICOOpenXRRuntimeSettings");
	static const TCHAR* OpenXRSettingsSection = TEXT("/Script/OpenXRHMD.OpenXRHMDSettings");
	static const TCHAR* AndroidDeviceProfileSection = TEXT("Android DeviceProfile");

	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	const TSharedRef<FJsonObject> PICOSettings = MakeShared<FJsonObject>();
	const TSharedRef<FJsonObject> OpenXRSettings = MakeShared<FJsonObject>();
	const TSharedRef<FJsonObject> DeviceProfile = MakeShared<FJsonObject>();
	const TSharedRef<FJsonObject> RuntimeCVars = MakeShared<FJsonObject>();

	AddConfigBool(PICOSettings, TEXT("useEngineBuiltIn"), PICORuntimeSettingsSection, TEXT("bUseEngineBuiltInFBFoveation"), GEngineIni);
	AddConfigString(PICOSettings, TEXT("startupLevel"), PICORuntimeSettingsSection, TEXT("FBFoveationLevel"), GEngineIni);
	AddConfigBool(OpenXRSettings, TEXT("enabled"), OpenXRSettingsSection, TEXT("bIsFBFoveationEnabled"), GEngineIni);

	const bool bSelectionKnown = PICOSettings->GetBoolField(TEXT("useEngineBuiltInFound"));
	const bool bUseEngineBuiltIn = PICOSettings->GetBoolField(TEXT("useEngineBuiltIn"));
	const bool bEngineSettingKnown = OpenXRSettings->GetBoolField(TEXT("enabledFound"));
	const bool bEngineEnabled = OpenXRSettings->GetBoolField(TEXT("enabled"));
	Result->SetStringField(
		TEXT("selectedGenerator"),
		bSelectionKnown ? (bUseEngineBuiltIn ? TEXT("engine") : TEXT("pico_cached_fdm")) : TEXT("unknown"));
	Result->SetBoolField(TEXT("generatorSelectionMatchesOpenXRSetting"), !bSelectionKnown || !bEngineSettingKnown || bUseEngineBuiltIn == bEngineEnabled);

	const FString DeviceProfilesPath = FConfigCacheIni::NormalizeConfigIniPath(
		FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("DefaultDeviceProfiles.ini")));
	DeviceProfile->SetStringField(TEXT("path"), DeviceProfilesPath);
	DeviceProfile->SetBoolField(TEXT("exists"), IFileManager::Get().FileExists(*DeviceProfilesPath));
	DeviceProfile->SetStringField(TEXT("section"), AndroidDeviceProfileSection);

	TArray<FString> DeviceProfileCVars;
	FConfigFile DeviceProfiles;
	if (DeviceProfile->GetBoolField(TEXT("exists")))
	{
		DeviceProfiles.Read(DeviceProfilesPath);
		DeviceProfiles.GetArray(AndroidDeviceProfileSection, TEXT("CVars"), DeviceProfileCVars);
	}

	TArray<TSharedPtr<FJsonValue>> DeviceProfileCVarValues;
	for (const FString& CVar : DeviceProfileCVars)
	{
		DeviceProfileCVarValues.Add(MakeShared<FJsonValueString>(CVar));
	}
	DeviceProfile->SetArrayField(TEXT("cvars"), DeviceProfileCVarValues);

	RuntimeCVars->SetObjectField(TEXT("engineLevel"), CVarToJson(TEXT("xr.OpenXRFBFoveationLevel")));
	RuntimeCVars->SetObjectField(TEXT("picoLevel"), CVarToJson(TEXT("xr.PICO.FBFoveationLevel")));

	Result->SetObjectField(TEXT("picoRuntimeSettings"), PICOSettings);
	Result->SetObjectField(TEXT("openXRSettings"), OpenXRSettings);
	Result->SetObjectField(TEXT("androidDeviceProfile"), DeviceProfile);
	Result->SetObjectField(TEXT("runtimeCVars"), RuntimeCVars);
	Result->SetStringField(TEXT("restartRequirement"), TEXT("Changing the generator selection requires an application restart."));
	return JsonToString(Result);
}

FString UPICOOpenXRDiagnosticToolset::GetAndroidConfigSnapshot()
{
	static const TCHAR* PackagingSection = TEXT("/Script/UnrealEd.ProjectPackagingSettings");
	static const TCHAR* AndroidSection = TEXT("/Script/AndroidRuntimeSettings.AndroidRuntimeSettings");

	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	const TSharedRef<FJsonObject> Packaging = MakeShared<FJsonObject>();
	const TSharedRef<FJsonObject> Android = MakeShared<FJsonObject>();
	const TSharedRef<FJsonObject> AndroidSDKSettings = MakeShared<FJsonObject>();
	const FAndroidSdkSetupInfo AndroidSdkSetupInfo = GetAndroidSdkSetupInfo();

	Packaging->SetStringField(TEXT("iniFile"), GGameIni);
	AddConfigBool(Packaging, TEXT("forDistribution"), PackagingSection, TEXT("ForDistribution"), GGameIni);
	AddConfigString(Packaging, TEXT("buildConfiguration"), PackagingSection, TEXT("BuildConfiguration"), GGameIni);

	Android->SetStringField(TEXT("iniFile"), GEngineIni);
	AddConfigString(Android, TEXT("packageName"), AndroidSection, TEXT("PackageName"), GEngineIni);
	AddConfigString(Android, TEXT("keyStore"), AndroidSection, TEXT("KeyStore"), GEngineIni);
	AddConfigString(Android, TEXT("keyAlias"), AndroidSection, TEXT("KeyAlias"), GEngineIni);
	AddConfigBool(Android, TEXT("packageForMetaQuest"), AndroidSection, TEXT("bPackageForMetaQuest"), GEngineIni);
	AddConfigBool(Android, TEXT("packageForOpenXRImmersive"), AndroidSection, TEXT("bPackageForOpenXRImmersive"), GEngineIni);
	AddConfigBool(Android, TEXT("supportsVulkan"), AndroidSection, TEXT("bSupportsVulkan"), GEngineIni);
	AddConfigBool(Android, TEXT("buildForES31"), AndroidSection, TEXT("bBuildForES31"), GEngineIni);
	AddConfigBool(Android, TEXT("buildForArm64"), AndroidSection, TEXT("bBuildForArm64"), GEngineIni);
	AddConfigBool(Android, TEXT("buildForX8664"), AndroidSection, TEXT("bBuildForX8664"), GEngineIni);

	AndroidSDKSettings->SetObjectField(TEXT("setup"), AndroidSdkSetupInfoToJson(AndroidSdkSetupInfo));
	AndroidSDKSettings->SetBoolField(TEXT("effectiveSDKPathExists"), DirectoryExists(AndroidSdkSetupInfo.EffectiveSDKPath));
	AndroidSDKSettings->SetBoolField(TEXT("effectiveNDKPathExists"), DirectoryExists(AndroidSdkSetupInfo.EffectiveNDKPath));
	AndroidSDKSettings->SetBoolField(TEXT("effectiveJavaPathExists"), DirectoryExists(AndroidSdkSetupInfo.EffectiveJavaPath));
	AndroidSDKSettings->SetStringField(TEXT("effectiveJavaExecutable"), GetAndroidJavaExecutablePath(AndroidSdkSetupInfo.EffectiveJavaPath));
	AndroidSDKSettings->SetBoolField(TEXT("effectiveJavaExecutableExists"), FileExists(GetAndroidJavaExecutablePath(AndroidSdkSetupInfo.EffectiveJavaPath)));

	Result->SetObjectField(TEXT("ProjectPackagingSettings"), Packaging);
	Result->SetObjectField(TEXT("AndroidRuntimeSettings"), Android);
	Result->SetObjectField(TEXT("AndroidSDKSettings"), AndroidSDKSettings);
	return JsonToString(Result);
}
