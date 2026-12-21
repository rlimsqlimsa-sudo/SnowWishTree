// Copyright 2024 PICO Inc. All Rights Reserved.

#include "PICOAndroidDeviceToolset.h"

#include "Dom/JsonObject.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "SocketSubsystem.h"
#include "Sockets.h"

namespace PICOAndroidDeviceToolsetPrivate
{
constexpr int32 MaxDeviceOutputChars = 24000;
constexpr int32 UnrealTraceRecorderPort = 1981;
constexpr int32 UnrealTraceStorePort = 1989;
constexpr const TCHAR* AndroidSDKSettingsSection = TEXT("/Script/AndroidPlatformEditor.AndroidSDKSettings");

bool CanConnectToLocalTcpPort(int32 Port)
{
	ISocketSubsystem* SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!SocketSubsystem)
	{
		return false;
	}

	TSharedRef<FInternetAddr> Address = SocketSubsystem->CreateInternetAddr();
	bool bIpValid = false;
	Address->SetIp(TEXT("127.0.0.1"), bIpValid);
	Address->SetPort(Port);
	FSocket* Socket = SocketSubsystem->CreateSocket(NAME_Stream, TEXT("PICOUnrealMCPTraceProbe"), false);
	if (!bIpValid || !Socket)
	{
		if (Socket)
		{
			SocketSubsystem->DestroySocket(Socket);
		}
		return false;
	}

	const bool bConnected = Socket->Connect(*Address);
	Socket->Close();
	SocketSubsystem->DestroySocket(Socket);
	return bConnected;
}

bool WaitForLocalTcpPort(int32 Port, int32 Attempts = 20)
{
	for (int32 Attempt = 0; Attempt < Attempts; ++Attempt)
	{
		if (CanConnectToLocalTcpPort(Port))
		{
			return true;
		}
		FPlatformProcess::Sleep(0.1f);
	}
	return false;
}

FString DeviceJsonToString(const TSharedRef<FJsonObject>& Object)
{
	FString Output;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Output);
	FJsonSerializer::Serialize(Object, Writer);
	return Output;
}

TSharedPtr<FJsonValue> StringValue(const FString& Value)
{
	return MakeShared<FJsonValueString>(Value);
}

void SetStringArrayField(const TSharedRef<FJsonObject>& Object, const FString& FieldName, const TArray<FString>& Values)
{
	TArray<TSharedPtr<FJsonValue>> JsonValues;
	for (const FString& Value : Values)
	{
		JsonValues.Add(StringValue(Value));
	}
	Object->SetArrayField(FieldName, JsonValues);
}

FString TailOutput(const FString& Output)
{
	if (Output.Len() <= MaxDeviceOutputChars)
	{
		return Output;
	}
	return Output.Right(MaxDeviceOutputChars);
}

FString QuoteArg(const FString& Value)
{
	FString Escaped = Value;
	Escaped.ReplaceInline(TEXT("\""), TEXT("\\\""));
	return FString::Printf(TEXT("\"%s\""), *Escaped);
}

FString QuoteAndroidShellArg(const FString& Value)
{
	FString Escaped = Value;
	Escaped.ReplaceInline(TEXT("'"), TEXT("'\\''"));
	return FString::Printf(TEXT("'%s'"), *Escaped);
}

FString TrimDirectoryConfigValue(const FString& InValue)
{
	FString Result = InValue;
	Result.TrimStartAndEndInline();
	if (Result.StartsWith(TEXT("(Path=\"")) && Result.EndsWith(TEXT("\")")))
	{
		Result = Result.Mid(7, Result.Len() - 9);
	}
	Result.TrimStartAndEndInline();
	return Result;
}

FString GetProjectPath()
{
	return FPaths::ConvertRelativePathToFull(FPaths::GetProjectFilePath());
}

FString GetProjectDir()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
}

FString GetProjectName()
{
	return FApp::GetProjectName();
}

FString GetEngineDir()
{
	return FPaths::ConvertRelativePathToFull(FPaths::EngineDir());
}

FString GetAndroidSDKRoot()
{
	FString SDKPathSetting;
	if (GConfig && GConfig->GetString(AndroidSDKSettingsSection, TEXT("SDKPath"), SDKPathSetting, GEngineIni))
	{
		const FString Trimmed = TrimDirectoryConfigValue(SDKPathSetting);
		if (!Trimmed.IsEmpty())
		{
			return Trimmed;
		}
	}

	const FString AndroidSDKRoot = FPlatformMisc::GetEnvironmentVariable(TEXT("ANDROID_SDK_ROOT"));
	if (!AndroidSDKRoot.IsEmpty())
	{
		return AndroidSDKRoot;
	}

	return FPlatformMisc::GetEnvironmentVariable(TEXT("ANDROID_HOME"));
}

FString GetAdbPath()
{
	const FString SDKRoot = GetAndroidSDKRoot();
	if (!SDKRoot.IsEmpty())
	{
#if PLATFORM_WINDOWS
		return FPaths::Combine(SDKRoot, TEXT("platform-tools"), TEXT("adb.exe"));
#else
		return FPaths::Combine(SDKRoot, TEXT("platform-tools"), TEXT("adb"));
#endif
	}

#if PLATFORM_WINDOWS
	return TEXT("adb.exe");
#else
	return TEXT("adb");
#endif
}

FString GetTraceServerPath()
{
#if PLATFORM_WINDOWS
	return FPaths::Combine(GetEngineDir(), TEXT("Binaries"), TEXT("Win64"), TEXT("UnrealTraceServer.exe"));
#elif PLATFORM_MAC
	return FPaths::Combine(GetEngineDir(), TEXT("Binaries"), TEXT("Mac"), TEXT("UnrealTraceServer"));
#else
	return FPaths::Combine(GetEngineDir(), TEXT("Binaries"), TEXT("Linux"), TEXT("UnrealTraceServer"));
#endif
}

FString GetInsightsPath()
{
#if PLATFORM_WINDOWS
	return FPaths::Combine(GetEngineDir(), TEXT("Binaries"), TEXT("Win64"), TEXT("UnrealInsights.exe"));
#elif PLATFORM_MAC
	return FPaths::Combine(GetEngineDir(), TEXT("Binaries"), TEXT("Mac"), TEXT("UnrealInsights"));
#else
	return FPaths::Combine(GetEngineDir(), TEXT("Binaries"), TEXT("Linux"), TEXT("UnrealInsights"));
#endif
}

FString MakeAdbArguments(const FString& DeviceSerial, const TArray<FString>& Args)
{
	TArray<FString> FinalArgs;
	if (!DeviceSerial.IsEmpty())
	{
		FinalArgs.Add(TEXT("-s"));
		FinalArgs.Add(DeviceSerial);
	}
	FinalArgs.Append(Args);

	TArray<FString> Quoted;
	for (const FString& Arg : FinalArgs)
	{
		Quoted.Add(Arg.Contains(TEXT(" ")) ? QuoteArg(Arg) : Arg);
	}
	return FString::Join(Quoted, TEXT(" "));
}

bool Exec(const FString& Executable, const FString& Arguments, const FString& WorkingDir, int32& OutReturnCode, FString& OutStdOut, FString& OutStdErr)
{
	return FPlatformProcess::ExecProcess(*Executable, *Arguments, &OutReturnCode, &OutStdOut, &OutStdErr, WorkingDir.IsEmpty() ? nullptr : *WorkingDir);
}

FString ResolveLauncherActivity(const FString& AdbPath, const FString& DeviceSerial, const FString& PackageName, int32& OutReturnCode, FString& OutStdOut, FString& OutStdErr)
{
	Exec(AdbPath, MakeAdbArguments(DeviceSerial, { TEXT("shell"), TEXT("cmd"), TEXT("package"), TEXT("resolve-activity"), TEXT("--brief"), PackageName }), FString(), OutReturnCode, OutStdOut, OutStdErr);

	TArray<FString> Lines;
	OutStdOut.ParseIntoArrayLines(Lines);
	for (FString Line : Lines)
	{
		Line.TrimStartAndEndInline();
		if (Line.StartsWith(PackageName) && Line.Contains(TEXT("/")))
		{
			return Line;
		}
	}

	return FString();
}

TArray<FString> GetInstallScriptCandidates()
{
	const FString ProjectDir = GetProjectDir();
	const FString ProjectName = GetProjectName();
#if PLATFORM_WINDOWS
	const TArray<FString> ScriptNames = { FString::Printf(TEXT("Install_%s-arm64.bat"), *ProjectName) };
#else
	const TArray<FString> ScriptNames = { FString::Printf(TEXT("Install_%s-arm64.command"), *ProjectName), FString::Printf(TEXT("Install_%s-arm64.sh"), *ProjectName) };
#endif

	const TArray<FString> Directories = {
		FPaths::Combine(ProjectDir, TEXT("Android_ASTC")),
		FPaths::Combine(ProjectDir, TEXT("Saved"), TEXT("StagedBuilds"), TEXT("Archive"), TEXT("Android_ASTC"))
	};

	TArray<FString> Candidates;
	for (const FString& Directory : Directories)
	{
		for (const FString& ScriptName : ScriptNames)
		{
			Candidates.Add(FPaths::Combine(Directory, ScriptName));
		}
	}
	return Candidates;
}

FString ResolveInstallScriptPath()
{
	for (const FString& Candidate : GetInstallScriptCandidates())
	{
		if (FPaths::FileExists(Candidate))
		{
			return Candidate;
		}
	}
	return FString();
}

FString GetExpectedApkPath()
{
	return FPaths::Combine(GetProjectDir(), TEXT("Android_ASTC"), FString::Printf(TEXT("%s-arm64.apk"), *GetProjectName()));
}

bool IsPackageChar(const TCHAR Char)
{
	return FChar::IsAlnum(Char) || Char == TEXT('_') || Char == TEXT('.');
}

FString ExtractPackageAfterToken(const FString& Content, const FString& Token)
{
	int32 SearchStart = 0;
	while (true)
	{
		const int32 TokenIndex = Content.Find(Token, ESearchCase::IgnoreCase, ESearchDir::FromStart, SearchStart);
		if (TokenIndex == INDEX_NONE)
		{
			return FString();
		}

		int32 Cursor = TokenIndex + Token.Len();
		while (Cursor < Content.Len() && FChar::IsWhitespace(Content[Cursor]))
		{
			++Cursor;
		}

		int32 End = Cursor;
		while (End < Content.Len() && IsPackageChar(Content[End]))
		{
			++End;
		}

		if (End > Cursor)
		{
			const FString Candidate = Content.Mid(Cursor, End - Cursor);
			if (Candidate.Contains(TEXT(".")))
			{
				return Candidate;
			}
		}

		SearchStart = TokenIndex + Token.Len();
	}
}

FString TryParsePackageNameFromInstallScript(const FString& InstallScriptPath)
{
	FString Content;
	if (!FFileHelper::LoadFileToString(Content, *InstallScriptPath))
	{
		return FString();
	}

	const TArray<FString> Tokens = {
		TEXT("uninstall "),
		TEXT("pm grant "),
		TEXT("pm list packages "),
		TEXT("monkey -p ")
	};

	for (const FString& Token : Tokens)
	{
		const FString PackageName = ExtractPackageAfterToken(Content, Token);
		if (!PackageName.IsEmpty())
		{
			return PackageName;
		}
	}
	return FString();
}

TArray<TSharedPtr<FJsonValue>> ParseAdbDevices(const FString& DevicesOutput)
{
	TArray<TSharedPtr<FJsonValue>> Devices;
	TArray<FString> Lines;
	DevicesOutput.ParseIntoArrayLines(Lines);
	for (const FString& Line : Lines)
	{
		FString Trimmed = Line;
		Trimmed.TrimStartAndEndInline();
		if (Trimmed.IsEmpty() || Trimmed.StartsWith(TEXT("List of devices")))
		{
			continue;
		}

		TArray<FString> Parts;
		Trimmed.ParseIntoArrayWS(Parts);
		if (Parts.Num() >= 2 && Parts[1] == TEXT("device"))
		{
			const TSharedRef<FJsonObject> Device = MakeShared<FJsonObject>();
			Device->SetStringField(TEXT("serial"), Parts[0]);
			Device->SetStringField(TEXT("state"), Parts[1]);
			Devices.Add(MakeShared<FJsonValueObject>(Device));
		}
	}
	return Devices;
}

TArray<FString> GetConnectedDeviceSerials(const FString& AdbPath, FString& OutRawOutput, FString& OutError)
{
	int32 ReturnCode = -1;
	FString StdErr;
	Exec(AdbPath, TEXT("devices"), FString(), ReturnCode, OutRawOutput, StdErr);
	OutError = StdErr;

	TArray<FString> Serials;
	TArray<FString> Lines;
	OutRawOutput.ParseIntoArrayLines(Lines);
	for (const FString& Line : Lines)
	{
		FString Trimmed = Line;
		Trimmed.TrimStartAndEndInline();
		TArray<FString> Parts;
		Trimmed.ParseIntoArrayWS(Parts);
		if (Parts.Num() >= 2 && Parts[1] == TEXT("device"))
		{
			Serials.Add(Parts[0]);
		}
	}
	return Serials;
}

FString ResolveDeviceSerialOrError(const FString& RequestedSerial, const FString& AdbPath, FString& OutError)
{
	FString RawOutput;
	FString RawError;
	const TArray<FString> Serials = GetConnectedDeviceSerials(AdbPath, RawOutput, RawError);
	if (Serials.Num() == 0)
	{
		OutError = TEXT("No connected adb device was found.");
		return FString();
	}

	FString TrimmedSerial = RequestedSerial;
	TrimmedSerial.TrimStartAndEndInline();
	if (!TrimmedSerial.IsEmpty())
	{
		if (!Serials.Contains(TrimmedSerial))
		{
			OutError = FString::Printf(TEXT("Requested device serial is not connected: %s"), *TrimmedSerial);
			return FString();
		}
		return TrimmedSerial;
	}

	if (Serials.Num() == 1)
	{
		return Serials[0];
	}

	OutError = FString::Printf(TEXT("Multiple adb devices are connected. Pass one DeviceSerial explicitly: %s"), *FString::Join(Serials, TEXT(", ")));
	return FString();
}

FString BuildInsightsCommandLine(const FString& ProjectName, const FString& TraceChannels)
{
	FString Channels = TraceChannels;
	Channels.TrimStartAndEndInline();
	if (Channels.IsEmpty())
	{
		Channels = TEXT("Bookmark,Frame,CPU,GPU,LoadTime,File");
	}
	return FString::Printf(TEXT("../../../%s/%s.uproject -tracehost=127.0.0.1 -trace=%s -statnamedevents"), *ProjectName, *ProjectName, *Channels);
}

TSharedRef<FJsonObject> MakeBaseResult(const FString& Tool)
{
	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetStringField(TEXT("toolset"), TEXT("PICOUnrealMCP.PICOAndroidDeviceToolset"));
	Result->SetStringField(TEXT("tool"), Tool);
	Result->SetStringField(TEXT("projectPath"), GetProjectPath());
	Result->SetStringField(TEXT("projectName"), GetProjectName());
	Result->SetStringField(TEXT("adbPath"), GetAdbPath());
	return Result;
}
}

FString UPICOAndroidDeviceToolset::GetAndroidDeviceReport()
{
	const TSharedRef<FJsonObject> Result = PICOAndroidDeviceToolsetPrivate::MakeBaseResult(TEXT("GetAndroidDeviceReport"));
	const FString AdbPath = PICOAndroidDeviceToolsetPrivate::GetAdbPath();
	Result->SetBoolField(TEXT("adbExists"), FPaths::FileExists(AdbPath));

	int32 ReturnCode = -1;
	FString StdOut;
	FString StdErr;
	const bool bRan = PICOAndroidDeviceToolsetPrivate::Exec(AdbPath, TEXT("devices"), FString(), ReturnCode, StdOut, StdErr);
	Result->SetBoolField(TEXT("ranAdbDevices"), bRan);
	Result->SetNumberField(TEXT("exitCode"), ReturnCode);
	Result->SetStringField(TEXT("status"), bRan && ReturnCode == 0 ? TEXT("ok") : TEXT("error"));
	Result->SetArrayField(TEXT("devices"), PICOAndroidDeviceToolsetPrivate::ParseAdbDevices(StdOut));
	Result->SetStringField(TEXT("stdout"), PICOAndroidDeviceToolsetPrivate::TailOutput(StdOut));
	Result->SetStringField(TEXT("stderr"), PICOAndroidDeviceToolsetPrivate::TailOutput(StdErr));
	return PICOAndroidDeviceToolsetPrivate::DeviceJsonToString(Result);
}

FString UPICOAndroidDeviceToolset::GetPackagedApkInstallPlan()
{
	const TSharedRef<FJsonObject> Result = PICOAndroidDeviceToolsetPrivate::MakeBaseResult(TEXT("GetPackagedApkInstallPlan"));
	const TArray<FString> Candidates = PICOAndroidDeviceToolsetPrivate::GetInstallScriptCandidates();
	const FString InstallScriptPath = PICOAndroidDeviceToolsetPrivate::ResolveInstallScriptPath();
	const FString PackageName = InstallScriptPath.IsEmpty() ? FString() : PICOAndroidDeviceToolsetPrivate::TryParsePackageNameFromInstallScript(InstallScriptPath);

	Result->SetStringField(TEXT("status"), InstallScriptPath.IsEmpty() ? TEXT("error") : (PackageName.IsEmpty() ? TEXT("warning") : TEXT("ok")));
	PICOAndroidDeviceToolsetPrivate::SetStringArrayField(Result, TEXT("installScriptCandidates"), Candidates);
	Result->SetStringField(TEXT("installScriptPath"), InstallScriptPath);
	Result->SetStringField(TEXT("packageName"), PackageName);
	Result->SetStringField(TEXT("expectedApkPath"), PICOAndroidDeviceToolsetPrivate::GetExpectedApkPath());
	Result->SetBoolField(TEXT("expectedApkExists"), FPaths::FileExists(PICOAndroidDeviceToolsetPrivate::GetExpectedApkPath()));
	Result->SetStringField(TEXT("recommendation"), TEXT("Package Android APK first if no install script exists. Use Unreal's generated install script rather than manual adb install."));
	return PICOAndroidDeviceToolsetPrivate::DeviceJsonToString(Result);
}

FString UPICOAndroidDeviceToolset::InstallPackagedApkAndLaunch(const FString& DeviceSerial, bool bDryRun)
{
	const TSharedRef<FJsonObject> Result = PICOAndroidDeviceToolsetPrivate::MakeBaseResult(TEXT("InstallPackagedApkAndLaunch"));
	Result->SetBoolField(TEXT("dryRun"), bDryRun);

	const FString AdbPath = PICOAndroidDeviceToolsetPrivate::GetAdbPath();
	const FString InstallScriptPath = PICOAndroidDeviceToolsetPrivate::ResolveInstallScriptPath();
	const FString PackageName = InstallScriptPath.IsEmpty() ? FString() : PICOAndroidDeviceToolsetPrivate::TryParsePackageNameFromInstallScript(InstallScriptPath);
	FString DeviceError;
	const FString ResolvedSerial = PICOAndroidDeviceToolsetPrivate::ResolveDeviceSerialOrError(DeviceSerial, AdbPath, DeviceError);

	Result->SetStringField(TEXT("installScriptPath"), InstallScriptPath);
	Result->SetStringField(TEXT("packageName"), PackageName);
	Result->SetStringField(TEXT("deviceSerial"), ResolvedSerial);

	if (InstallScriptPath.IsEmpty() || PackageName.IsEmpty() || ResolvedSerial.IsEmpty())
	{
		Result->SetStringField(TEXT("status"), TEXT("error"));
		Result->SetStringField(TEXT("error"), InstallScriptPath.IsEmpty() ? TEXT("No packaged install script was found.") : (PackageName.IsEmpty() ? TEXT("Could not parse package name from install script.") : DeviceError));
		return PICOAndroidDeviceToolsetPrivate::DeviceJsonToString(Result);
	}

#if PLATFORM_WINDOWS
	const FString InstallExecutable = TEXT("cmd.exe");
	const FString InstallArguments = FString::Printf(TEXT("/C %s %s"), *PICOAndroidDeviceToolsetPrivate::QuoteArg(InstallScriptPath), *ResolvedSerial);
#else
	const FString InstallExecutable = TEXT("bash");
	const FString InstallArguments = FString::Printf(TEXT("%s %s"), *PICOAndroidDeviceToolsetPrivate::QuoteArg(InstallScriptPath), *ResolvedSerial);
#endif
	Result->SetStringField(TEXT("installExecutable"), InstallExecutable);
	Result->SetStringField(TEXT("installArguments"), InstallArguments);
	Result->SetStringField(TEXT("launchCommand"), FString::Printf(TEXT("%s %s"), *AdbPath, *PICOAndroidDeviceToolsetPrivate::MakeAdbArguments(ResolvedSerial, { TEXT("shell"), TEXT("monkey"), TEXT("-p"), PackageName, TEXT("-c"), TEXT("android.intent.category.LAUNCHER"), TEXT("1") })));

	if (bDryRun)
	{
		Result->SetStringField(TEXT("status"), TEXT("dryRun"));
		return PICOAndroidDeviceToolsetPrivate::DeviceJsonToString(Result);
	}

	int32 InstallCode = -1;
	FString InstallOut;
	FString InstallErr;
	PICOAndroidDeviceToolsetPrivate::Exec(InstallExecutable, InstallArguments, FPaths::GetPath(InstallScriptPath), InstallCode, InstallOut, InstallErr);
	const bool bInstallSucceeded =
		InstallCode == 0 &&
		InstallOut.Contains(TEXT("Success"), ESearchCase::IgnoreCase) &&
		!InstallOut.Contains(TEXT("Failure"), ESearchCase::IgnoreCase) &&
		!InstallErr.Contains(TEXT("Failure"), ESearchCase::IgnoreCase);

	Result->SetNumberField(TEXT("installExitCode"), InstallCode);
	Result->SetBoolField(TEXT("installOutputConfirmedSuccess"), bInstallSucceeded);
	Result->SetStringField(TEXT("installStdoutTail"), PICOAndroidDeviceToolsetPrivate::TailOutput(InstallOut));
	Result->SetStringField(TEXT("installStderrTail"), PICOAndroidDeviceToolsetPrivate::TailOutput(InstallErr));
	if (!bInstallSucceeded)
	{
		Result->SetStringField(TEXT("status"), TEXT("failed"));
		Result->SetStringField(TEXT("error"), TEXT("The install script did not report a successful adb install. Launch was skipped to avoid running a stale package."));
		return PICOAndroidDeviceToolsetPrivate::DeviceJsonToString(Result);
	}

	int32 ClearCode = -1;
	FString ClearOut;
	FString ClearErr;
	PICOAndroidDeviceToolsetPrivate::Exec(AdbPath, PICOAndroidDeviceToolsetPrivate::MakeAdbArguments(ResolvedSerial, { TEXT("logcat"), TEXT("-c") }), FString(), ClearCode, ClearOut, ClearErr);

	int32 LaunchCode = -1;
	FString LaunchOut;
	FString LaunchErr;
	PICOAndroidDeviceToolsetPrivate::Exec(AdbPath, PICOAndroidDeviceToolsetPrivate::MakeAdbArguments(ResolvedSerial, { TEXT("shell"), TEXT("monkey"), TEXT("-p"), PackageName, TEXT("-c"), TEXT("android.intent.category.LAUNCHER"), TEXT("1") }), FString(), LaunchCode, LaunchOut, LaunchErr);

	Result->SetNumberField(TEXT("clearLogcatExitCode"), ClearCode);
	Result->SetNumberField(TEXT("launchExitCode"), LaunchCode);
	Result->SetStringField(TEXT("launchStdoutTail"), PICOAndroidDeviceToolsetPrivate::TailOutput(LaunchOut));
	Result->SetStringField(TEXT("launchStderrTail"), PICOAndroidDeviceToolsetPrivate::TailOutput(LaunchErr));
	Result->SetStringField(TEXT("status"), InstallCode == 0 && LaunchCode == 0 ? TEXT("completed") : TEXT("failed"));
	return PICOAndroidDeviceToolsetPrivate::DeviceJsonToString(Result);
}

FString UPICOAndroidDeviceToolset::GetRecentLogcat(const FString& DeviceSerial, int32 LineCount)
{
	const TSharedRef<FJsonObject> Result = PICOAndroidDeviceToolsetPrivate::MakeBaseResult(TEXT("GetRecentLogcat"));
	const FString AdbPath = PICOAndroidDeviceToolsetPrivate::GetAdbPath();
	FString DeviceError;
	const FString ResolvedSerial = PICOAndroidDeviceToolsetPrivate::ResolveDeviceSerialOrError(DeviceSerial, AdbPath, DeviceError);
	const int32 ClampedLineCount = FMath::Clamp(LineCount <= 0 ? 300 : LineCount, 1, 2000);
	Result->SetStringField(TEXT("deviceSerial"), ResolvedSerial);
	Result->SetNumberField(TEXT("lineCount"), ClampedLineCount);

	if (ResolvedSerial.IsEmpty())
	{
		Result->SetStringField(TEXT("status"), TEXT("error"));
		Result->SetStringField(TEXT("error"), DeviceError);
		return PICOAndroidDeviceToolsetPrivate::DeviceJsonToString(Result);
	}

	int32 ReturnCode = -1;
	FString StdOut;
	FString StdErr;
	PICOAndroidDeviceToolsetPrivate::Exec(AdbPath, PICOAndroidDeviceToolsetPrivate::MakeAdbArguments(ResolvedSerial, { TEXT("logcat"), TEXT("-d"), TEXT("-t"), FString::FromInt(ClampedLineCount) }), FString(), ReturnCode, StdOut, StdErr);
	Result->SetNumberField(TEXT("exitCode"), ReturnCode);
	Result->SetStringField(TEXT("status"), ReturnCode == 0 ? TEXT("completed") : TEXT("failed"));
	Result->SetStringField(TEXT("stdoutTail"), PICOAndroidDeviceToolsetPrivate::TailOutput(StdOut));
	Result->SetStringField(TEXT("stderrTail"), PICOAndroidDeviceToolsetPrivate::TailOutput(StdErr));
	return PICOAndroidDeviceToolsetPrivate::DeviceJsonToString(Result);
}

FString UPICOAndroidDeviceToolset::StartAndroidInsightsTrace(const FString& DeviceSerial, const FString& TraceChannels, bool bDryRun)
{
	const TSharedRef<FJsonObject> Result = PICOAndroidDeviceToolsetPrivate::MakeBaseResult(TEXT("StartAndroidInsightsTrace"));
	Result->SetBoolField(TEXT("dryRun"), bDryRun);

	const FString AdbPath = PICOAndroidDeviceToolsetPrivate::GetAdbPath();
	const FString InstallScriptPath = PICOAndroidDeviceToolsetPrivate::ResolveInstallScriptPath();
	const FString PackageName = InstallScriptPath.IsEmpty() ? FString() : PICOAndroidDeviceToolsetPrivate::TryParsePackageNameFromInstallScript(InstallScriptPath);
	FString DeviceError;
	const FString ResolvedSerial = PICOAndroidDeviceToolsetPrivate::ResolveDeviceSerialOrError(DeviceSerial, AdbPath, DeviceError);
	const FString ProjectName = PICOAndroidDeviceToolsetPrivate::GetProjectName();
	const FString TraceArguments = PICOAndroidDeviceToolsetPrivate::BuildInsightsCommandLine(ProjectName, TraceChannels);
	const FString TraceServerPath = PICOAndroidDeviceToolsetPrivate::GetTraceServerPath();
	const FString InsightsPath = PICOAndroidDeviceToolsetPrivate::GetInsightsPath();

	Result->SetStringField(TEXT("installScriptPath"), InstallScriptPath);
	Result->SetStringField(TEXT("packageName"), PackageName);
	Result->SetStringField(TEXT("deviceSerial"), ResolvedSerial);
	Result->SetStringField(TEXT("traceServerPath"), TraceServerPath);
	Result->SetStringField(TEXT("insightsPath"), InsightsPath);
	Result->SetStringField(TEXT("traceArguments"), TraceArguments);
	Result->SetNumberField(TEXT("traceRecorderPort"), PICOAndroidDeviceToolsetPrivate::UnrealTraceRecorderPort);
	Result->SetNumberField(TEXT("traceStorePort"), PICOAndroidDeviceToolsetPrivate::UnrealTraceStorePort);

	if (InstallScriptPath.IsEmpty() || PackageName.IsEmpty() || ResolvedSerial.IsEmpty() || !FPaths::FileExists(TraceServerPath) || !FPaths::FileExists(InsightsPath))
	{
		Result->SetStringField(TEXT("status"), TEXT("error"));
		Result->SetStringField(TEXT("error"), InstallScriptPath.IsEmpty() ? TEXT("No packaged install script was found.") : (PackageName.IsEmpty() ? TEXT("Could not parse package name from install script.") : (ResolvedSerial.IsEmpty() ? DeviceError : TEXT("UnrealTraceServer or UnrealInsights was not found."))));
		return PICOAndroidDeviceToolsetPrivate::DeviceJsonToString(Result);
	}

	if (bDryRun)
	{
		Result->SetStringField(TEXT("status"), TEXT("dryRun"));
		return PICOAndroidDeviceToolsetPrivate::DeviceJsonToString(Result);
	}

	FProcHandle TraceServerHandle = FPlatformProcess::CreateProc(*TraceServerPath, *FString::Printf(TEXT("fork --sponsor-mode 0 --port %d --recport %d"), PICOAndroidDeviceToolsetPrivate::UnrealTraceStorePort, PICOAndroidDeviceToolsetPrivate::UnrealTraceRecorderPort), true, false, false, nullptr, 0, nullptr, nullptr);
	FProcHandle InsightsHandle = FPlatformProcess::CreateProc(*InsightsPath, TEXT(""), true, false, false, nullptr, 0, nullptr, nullptr);
	FPlatformProcess::Sleep(0.25f);
	const bool bTraceServerLaunchAccepted = TraceServerHandle.IsValid();
	const bool bTraceServerAvailable =
		PICOAndroidDeviceToolsetPrivate::WaitForLocalTcpPort(PICOAndroidDeviceToolsetPrivate::UnrealTraceRecorderPort);
	const bool bInsightsRunning = InsightsHandle.IsValid() && FPlatformProcess::IsProcRunning(InsightsHandle);
	Result->SetBoolField(TEXT("traceServerLaunchAccepted"), bTraceServerLaunchAccepted);
	Result->SetBoolField(TEXT("traceServerAvailable"), bTraceServerAvailable);
	Result->SetBoolField(TEXT("insightsRunning"), bInsightsRunning);
	if (!bTraceServerAvailable && InsightsHandle.IsValid() && FPlatformProcess::IsProcRunning(InsightsHandle))
	{
		FPlatformProcess::TerminateProc(InsightsHandle, true);
	}
	if (!bInsightsRunning && TraceServerHandle.IsValid() && FPlatformProcess::IsProcRunning(TraceServerHandle))
	{
		FPlatformProcess::TerminateProc(TraceServerHandle, true);
	}
	if (TraceServerHandle.IsValid())
	{
		FPlatformProcess::CloseProc(TraceServerHandle);
	}
	if (InsightsHandle.IsValid())
	{
		FPlatformProcess::CloseProc(InsightsHandle);
	}
	if (!bTraceServerAvailable || !bInsightsRunning)
	{
		Result->SetStringField(TEXT("status"), TEXT("failed"));
		Result->SetStringField(TEXT("error"), TEXT("UnrealTraceServer did not open its recorder port or UnrealInsights exited during startup."));
		return PICOAndroidDeviceToolsetPrivate::DeviceJsonToString(Result);
	}

	int32 RemoveReverseCode = -1;
	FString RemoveReverseOut;
	FString RemoveReverseErr;
	PICOAndroidDeviceToolsetPrivate::Exec(
		AdbPath,
		PICOAndroidDeviceToolsetPrivate::MakeAdbArguments(ResolvedSerial, {
			TEXT("reverse"),
			TEXT("--remove"),
			FString::Printf(TEXT("tcp:%d"), PICOAndroidDeviceToolsetPrivate::UnrealTraceRecorderPort) }),
		FString(),
		RemoveReverseCode,
		RemoveReverseOut,
		RemoveReverseErr);

	int32 AddReverseCode = -1;
	FString AddReverseOut;
	FString AddReverseErr;
	PICOAndroidDeviceToolsetPrivate::Exec(
		AdbPath,
		PICOAndroidDeviceToolsetPrivate::MakeAdbArguments(ResolvedSerial, {
			TEXT("reverse"),
			FString::Printf(TEXT("tcp:%d"), PICOAndroidDeviceToolsetPrivate::UnrealTraceRecorderPort),
			FString::Printf(TEXT("tcp:%d"), PICOAndroidDeviceToolsetPrivate::UnrealTraceRecorderPort) }),
		FString(),
		AddReverseCode,
		AddReverseOut,
		AddReverseErr);

	int32 ResolveActivityCode = -1;
	FString ResolveActivityOut;
	FString ResolveActivityErr;
	const FString ActivityName = PICOAndroidDeviceToolsetPrivate::ResolveLauncherActivity(AdbPath, ResolvedSerial, PackageName, ResolveActivityCode, ResolveActivityOut, ResolveActivityErr);
	if (ActivityName.IsEmpty())
	{
		Result->SetNumberField(TEXT("adbReverseRemoveExitCode"), RemoveReverseCode);
		Result->SetNumberField(TEXT("adbReverseAddExitCode"), AddReverseCode);
		Result->SetNumberField(TEXT("resolveActivityExitCode"), ResolveActivityCode);
		Result->SetStringField(TEXT("resolveActivityStdoutTail"), PICOAndroidDeviceToolsetPrivate::TailOutput(ResolveActivityOut));
		Result->SetStringField(TEXT("resolveActivityStderrTail"), PICOAndroidDeviceToolsetPrivate::TailOutput(ResolveActivityErr));
		Result->SetStringField(TEXT("status"), TEXT("failed"));
		Result->SetStringField(TEXT("error"), TEXT("Could not resolve Android launcher activity for the package."));
		return PICOAndroidDeviceToolsetPrivate::DeviceJsonToString(Result);
	}

	int32 ForceStopCode = -1;
	FString ForceStopOut;
	FString ForceStopErr;
	PICOAndroidDeviceToolsetPrivate::Exec(AdbPath, PICOAndroidDeviceToolsetPrivate::MakeAdbArguments(ResolvedSerial, { TEXT("shell"), TEXT("am"), TEXT("force-stop"), PackageName }), FString(), ForceStopCode, ForceStopOut, ForceStopErr);

	int32 LaunchCode = -1;
	FString LaunchOut;
	FString LaunchErr;
	const FString ShellQuotedTraceArguments = PICOAndroidDeviceToolsetPrivate::QuoteAndroidShellArg(TraceArguments);
	PICOAndroidDeviceToolsetPrivate::Exec(AdbPath, PICOAndroidDeviceToolsetPrivate::MakeAdbArguments(ResolvedSerial, { TEXT("shell"), TEXT("am"), TEXT("start"), TEXT("-n"), ActivityName, TEXT("-a"), TEXT("android.intent.action.MAIN"), TEXT("-c"), TEXT("android.intent.category.LAUNCHER"), TEXT("-e"), TEXT("cmdline"), ShellQuotedTraceArguments }), FString(), LaunchCode, LaunchOut, LaunchErr);

	Result->SetNumberField(TEXT("adbReverseRemoveExitCode"), RemoveReverseCode);
	Result->SetNumberField(TEXT("adbReverseAddExitCode"), AddReverseCode);
	Result->SetNumberField(TEXT("forceStopExitCode"), ForceStopCode);
	Result->SetNumberField(TEXT("resolveActivityExitCode"), ResolveActivityCode);
	Result->SetNumberField(TEXT("launchExitCode"), LaunchCode);
	Result->SetStringField(TEXT("launchActivity"), ActivityName);
	Result->SetStringField(TEXT("launchCommandLine"), TraceArguments);
	Result->SetStringField(TEXT("adbReverseRemoveStdoutTail"), PICOAndroidDeviceToolsetPrivate::TailOutput(RemoveReverseOut));
	Result->SetStringField(TEXT("adbReverseRemoveStderrTail"), PICOAndroidDeviceToolsetPrivate::TailOutput(RemoveReverseErr));
	Result->SetStringField(TEXT("adbReverseAddStdoutTail"), PICOAndroidDeviceToolsetPrivate::TailOutput(AddReverseOut));
	Result->SetStringField(TEXT("adbReverseAddStderrTail"), PICOAndroidDeviceToolsetPrivate::TailOutput(AddReverseErr));
	Result->SetStringField(TEXT("resolveActivityStdoutTail"), PICOAndroidDeviceToolsetPrivate::TailOutput(ResolveActivityOut));
	Result->SetStringField(TEXT("resolveActivityStderrTail"), PICOAndroidDeviceToolsetPrivate::TailOutput(ResolveActivityErr));
	Result->SetStringField(TEXT("launchStdoutTail"), PICOAndroidDeviceToolsetPrivate::TailOutput(LaunchOut));
	Result->SetStringField(TEXT("launchStderrTail"), PICOAndroidDeviceToolsetPrivate::TailOutput(LaunchErr));
	Result->SetStringField(TEXT("status"), AddReverseCode == 0 && ForceStopCode == 0 && ResolveActivityCode == 0 && LaunchCode == 0 ? TEXT("completed") : TEXT("failed"));
	Result->SetStringField(TEXT("recommendedNextAction"), TEXT("Open the live session in Unreal Insights. Cancel/stop the Android app manually when the trace is complete."));
	return PICOAndroidDeviceToolsetPrivate::DeviceJsonToString(Result);
}
