// Copyright 2024 PICO Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FPICOAndroidRequirements
{
	FString Platform;
	FString BuildTools;
	FString CMake;
	FString Ndk;
	int32 MinimumJavaMajor = 0;
	FString DefaultSDKApiLevel;
	FString DefaultNdkApiLevel;
	FString SourceFile;
	FString SetupScript;
	FString JavaRequirementSource;
	FString BaseEngineConfig;
	bool bLoadedFromEngine = false;
	bool bLoadedFromAndroidSdkJson = false;
	bool bLoadedFromSetupScript = false;
	bool bLoadedJavaRequirement = false;
	bool bLoadedDefaultApiLevels = false;
};

struct FPICOWindowsCompilerRequirements
{
	FString MinimumVersion;
	TArray<FString> BannedVersionRanges;
	FString SourceFile;
	bool bLoadedFromEngine = false;
};

struct FPICOOpenXRRequirements
{
	FString VersionName;
	FString DeclaredEngineVersion;
	FString DescriptorFile;
	FString VerificationSourceFile;
	int32 MinimumAndroidApiLevel = 0;
	int32 TargetAndroidApiLevel = 0;
	bool bPluginFound = false;
	bool bLoadedAndroidApiRequirements = false;
};

struct FPICOUnrealMCPVersionInfo
{
	FString VersionName;
	FString DeclaredEngineVersion;
	FString DescriptorFile;
	bool bPluginFound = false;
};

FPICOAndroidRequirements GetPICOAndroidRequirements();
FPICOWindowsCompilerRequirements GetPICOWindowsCompilerRequirements();
FPICOOpenXRRequirements GetPICOOpenXRRequirements();
FPICOUnrealMCPVersionInfo GetPICOUnrealMCPVersionInfo();
bool IsPICOVersionAtLeast(const FString& Version, const FString& MinimumVersion);
bool IsPICOVersionInRange(const FString& Version, const FString& VersionRange);
bool IsPICOMsvcVersionSupported(const FString& Version, const FPICOWindowsCompilerRequirements& Requirements);
bool GetPICOJavaMajorVersion(const FString& JavaRoot, int32& OutMajorVersion, FString& OutVersionString);
