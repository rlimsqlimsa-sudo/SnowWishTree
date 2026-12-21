// Copyright 2024 PICO Inc. All Rights Reserved.

#include "PICOUnrealBuildToolset.h"

#include "Dom/JsonObject.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace PICOUnrealBuildToolsetPrivate
{
constexpr int32 MaxProcessOutputChars = 24000;

struct FBuildProcessState
{
	FProcHandle Handle;
	uint32 ProcessId = 0;
	int32 ExitCode = -1;
	FString Output;
	FString LogFile;
	FString ExpectedArtifact;
	FString Status = TEXT("idle");
};

FBuildProcessState BuildProcess;

FString BuildJsonToString(const TSharedRef<FJsonObject>& Object)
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

FString NormalizeOperation(const FString& Operation)
{
	FString Normalized = Operation;
	Normalized.TrimStartAndEndInline();
	Normalized.ReplaceInline(TEXT("-"), TEXT(""));
	Normalized.ReplaceInline(TEXT("_"), TEXT(""));
	Normalized.ReplaceInline(TEXT(" "), TEXT(""));
	return Normalized.ToLower();
}

FString QuoteArg(const FString& Value)
{
	if (Value.IsEmpty())
	{
		return TEXT("\"\"");
	}

	FString Escaped = Value;
	Escaped.ReplaceInline(TEXT("\""), TEXT("\\\""));
	return FString::Printf(TEXT("\"%s\""), *Escaped);
}

FString JoinArguments(const TArray<FString>& Args)
{
	TArray<FString> QuotedArgs;
	for (const FString& Arg : Args)
	{
		QuotedArgs.Add(Arg.Contains(TEXT(" ")) || Arg.Contains(TEXT("\\")) || Arg.Contains(TEXT("/")) && Arg.Contains(TEXT(":")) ? QuoteArg(Arg) : Arg);
	}
	return FString::Join(QuotedArgs, TEXT(" "));
}

FString GetProjectPath()
{
	return FPaths::ConvertRelativePathToFull(FPaths::GetProjectFilePath());
}

FString GetProjectDir()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
}

FString GetEngineDir()
{
	return FPaths::ConvertRelativePathToFull(FPaths::EngineDir());
}

FString GetRunUATPath()
{
#if PLATFORM_WINDOWS
	return FPaths::Combine(GetEngineDir(), TEXT("Build"), TEXT("BatchFiles"), TEXT("RunUAT.bat"));
#else
	return FPaths::Combine(GetEngineDir(), TEXT("Build"), TEXT("BatchFiles"), TEXT("RunUAT.sh"));
#endif
}

FString GetEditorCmdPath()
{
#if PLATFORM_WINDOWS
	return FPaths::Combine(GetEngineDir(), TEXT("Binaries"), TEXT("Win64"), TEXT("UnrealEditor-Cmd.exe"));
#elif PLATFORM_MAC
	return FPaths::Combine(GetEngineDir(), TEXT("Binaries"), TEXT("Mac"), TEXT("UnrealEditor-Cmd"));
#else
	return FPaths::Combine(GetEngineDir(), TEXT("Binaries"), TEXT("Linux"), TEXT("UnrealEditor-Cmd"));
#endif
}

FString MakeCommandExecutable(const FString& ScriptPath)
{
#if PLATFORM_WINDOWS
	return TEXT("cmd.exe");
#else
	return ScriptPath;
#endif
}

FString MakeCommandArguments(const FString& ScriptPath, const TArray<FString>& ScriptArgs)
{
#if PLATFORM_WINDOWS
	return FString::Printf(TEXT("/C %s %s"), *QuoteArg(ScriptPath), *JoinArguments(ScriptArgs));
#else
	return JoinArguments(ScriptArgs);
#endif
}

FString TailProcessOutput(const FString& Output)
{
	if (Output.Len() <= MaxProcessOutputChars)
	{
		return Output;
	}
	return Output.Right(MaxProcessOutputChars);
}

struct FBuildPlan
{
	FString Operation;
	FString Status = TEXT("ok");
	FString Error;
	FString ScriptPath;
	TArray<FString> ScriptArguments;
	FString Executable;
	FString Arguments;
	FString WorkingDirectory;
	FString LogFile;
	FString ExpectedArtifact;
	TArray<FString> Warnings;
	bool bRequiresApproval = true;
};

FBuildPlan MakeBuildPlan(const FString& Operation, const FString& PluginPath)
{
	(void)PluginPath;

	FBuildPlan Plan;
	const FString NormalizedOperation = NormalizeOperation(Operation);
	const FString ProjectPath = GetProjectPath();
	const FString ProjectDir = GetProjectDir();
	const FString ProjectName = FApp::GetProjectName();

	if (ProjectPath.IsEmpty())
	{
		Plan.Status = TEXT("error");
		Plan.Error = TEXT("Project path is unavailable. Open the Unreal project before calling this tool.");
		return Plan;
	}

	if (NormalizedOperation == TEXT("packageandroidapk") || NormalizedOperation == TEXT("packageandroid"))
	{
		Plan.Operation = TEXT("PackageAndroidApk");
		Plan.ScriptPath = GetRunUATPath();
		Plan.WorkingDirectory = ProjectDir;
		const FString EditorCmdPath = GetEditorCmdPath();
		Plan.ScriptArguments = {
			FString::Printf(TEXT("-ScriptsForProject=%s"), *ProjectPath),
			TEXT("Turnkey"),
			TEXT("-command=VerifySdk"),
			TEXT("-platform=Android"),
			TEXT("-UpdateIfNeeded"),
			FString::Printf(TEXT("-project=%s"), *ProjectPath),
			TEXT("BuildCookRun"),
			TEXT("-nop4"),
			TEXT("-utf8output"),
			TEXT("-nocompileeditor"),
			TEXT("-skipbuildeditor"),
			TEXT("-cook"),
			FString::Printf(TEXT("-project=%s"), *ProjectPath),
			FString::Printf(TEXT("-target=%s"), *ProjectName),
			FString::Printf(TEXT("-unrealexe=%s"), *EditorCmdPath),
			TEXT("-platform=Android"),
			TEXT("-cookflavor=ASTC"),
			TEXT("-installed"),
			TEXT("-zenstore"),
			TEXT("-SkipCookingErrorSummary"),
			TEXT("-stage"),
			TEXT("-archive"),
			TEXT("-package"),
			TEXT("-build"),
			TEXT("-pak"),
			TEXT("-iostore"),
			TEXT("-compressed"),
			TEXT("-prereqs"),
			FString::Printf(TEXT("-archivedirectory=%s"), *ProjectDir),
			TEXT("-clientconfig=Development"),
			TEXT("-nocompile"),
			TEXT("-nocompileuat")
		};
		Plan.LogFile = FPaths::Combine(ProjectDir, TEXT("Saved"), TEXT("Logs"), TEXT("PICOUnrealMCP-UAT.log"));
		Plan.ScriptArguments.Add(FString::Printf(TEXT("-abslog=%s"), *Plan.LogFile));
		Plan.ExpectedArtifact = FPaths::Combine(ProjectDir, TEXT("Android_ASTC"), FString::Printf(TEXT("%s-arm64.apk"), *ProjectName));
		Plan.Warnings.Add(TEXT("Before packaging with the editor open, use PICOEditorLifecycleToolset.GetMCPServerAutoStartStatus and temporarily disable auto-start if needed."));
	}
	else
	{
		Plan.Status = TEXT("error");
		Plan.Error = TEXT("Unsupported Operation. Use PackageAndroidApk. Generic editor builds, Android target builds, and plugin packaging should use existing Unreal/IDE/build tooling unless a PICO-specific gap is proven.");
		return Plan;
	}

	if (!FPaths::FileExists(Plan.ScriptPath))
	{
		Plan.Status = TEXT("error");
		Plan.Error = FString::Printf(TEXT("Required Unreal script was not found: %s"), *Plan.ScriptPath);
	}

	Plan.Executable = MakeCommandExecutable(Plan.ScriptPath);
	Plan.Arguments = MakeCommandArguments(Plan.ScriptPath, Plan.ScriptArguments);
	return Plan;
}

TSharedRef<FJsonObject> BuildPlanToJson(const FBuildPlan& Plan)
{
	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetStringField(TEXT("toolset"), TEXT("PICOUnrealMCP.PICOUnrealBuildToolset"));
	Result->SetStringField(TEXT("operation"), Plan.Operation);
	Result->SetStringField(TEXT("status"), Plan.Status);
	Result->SetStringField(TEXT("error"), Plan.Error);
	Result->SetStringField(TEXT("scriptPath"), Plan.ScriptPath);
	SetStringArrayField(Result, TEXT("scriptArguments"), Plan.ScriptArguments);
	Result->SetStringField(TEXT("executable"), Plan.Executable);
	Result->SetStringField(TEXT("arguments"), Plan.Arguments);
	Result->SetStringField(TEXT("workingDirectory"), Plan.WorkingDirectory);
	Result->SetStringField(TEXT("logFile"), Plan.LogFile);
	Result->SetStringField(TEXT("expectedArtifact"), Plan.ExpectedArtifact);
	SetStringArrayField(Result, TEXT("warnings"), Plan.Warnings);
	Result->SetBoolField(TEXT("requiresExplicitApprovalToExecute"), Plan.bRequiresApproval);
	Result->SetBoolField(TEXT("dryRunSupported"), true);
	return Result;
}

void RefreshBuildProcess()
{
	if (!BuildProcess.LogFile.IsEmpty())
	{
		FFileHelper::LoadFileToString(BuildProcess.Output, *BuildProcess.LogFile);
	}

	if (!BuildProcess.Handle.IsValid() || BuildProcess.Status != TEXT("running") ||
		FPlatformProcess::IsProcRunning(BuildProcess.Handle))
	{
		return;
	}

	FPlatformProcess::GetProcReturnCode(BuildProcess.Handle, &BuildProcess.ExitCode);
	FPlatformProcess::CloseProc(BuildProcess.Handle);
	BuildProcess.Status = BuildProcess.ExitCode == 0 ? TEXT("completed") : TEXT("failed");
}

TSharedRef<FJsonObject> BuildProcessStatusJson(const FString& Tool)
{
	RefreshBuildProcess();
	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetStringField(TEXT("toolset"), TEXT("PICOUnrealMCP.PICOUnrealBuildToolset"));
	Result->SetStringField(TEXT("tool"), Tool);
	Result->SetStringField(TEXT("runStatus"), BuildProcess.Status);
	Result->SetNumberField(TEXT("processId"), BuildProcess.ProcessId);
	Result->SetNumberField(TEXT("exitCode"), BuildProcess.ExitCode);
	Result->SetStringField(TEXT("outputTail"), TailProcessOutput(BuildProcess.Output));
	Result->SetStringField(TEXT("logFile"), BuildProcess.LogFile);
	Result->SetStringField(TEXT("expectedArtifact"), BuildProcess.ExpectedArtifact);
	Result->SetBoolField(TEXT("expectedArtifactExists"), !BuildProcess.ExpectedArtifact.IsEmpty() && FPaths::FileExists(BuildProcess.ExpectedArtifact));
	Result->SetBoolField(TEXT("canCancel"), BuildProcess.Status == TEXT("running"));
	return Result;
}
}

FString UPICOUnrealBuildToolset::GetUnrealBuildAutomationPlan(const FString& Operation, const FString& PluginPath)
{
	return PICOUnrealBuildToolsetPrivate::BuildJsonToString(PICOUnrealBuildToolsetPrivate::BuildPlanToJson(PICOUnrealBuildToolsetPrivate::MakeBuildPlan(Operation, PluginPath)));
}

FString UPICOUnrealBuildToolset::RunUnrealBuildAutomation(const FString& Operation, const FString& PluginPath, bool bDryRun)
{
	const PICOUnrealBuildToolsetPrivate::FBuildPlan Plan = PICOUnrealBuildToolsetPrivate::MakeBuildPlan(Operation, PluginPath);
	const TSharedRef<FJsonObject> Result = PICOUnrealBuildToolsetPrivate::BuildPlanToJson(Plan);
	Result->SetStringField(TEXT("tool"), TEXT("RunUnrealBuildAutomation"));
	Result->SetBoolField(TEXT("dryRun"), bDryRun);

	if (Plan.Status != TEXT("ok"))
	{
		Result->SetStringField(TEXT("runStatus"), TEXT("notStarted"));
		return PICOUnrealBuildToolsetPrivate::BuildJsonToString(Result);
	}

	if (bDryRun)
	{
		Result->SetStringField(TEXT("runStatus"), TEXT("dryRun"));
		Result->SetStringField(TEXT("recommendedNextAction"), TEXT("Review the command plan. Execute with bDryRun=false only after explicit developer approval."));
		return PICOUnrealBuildToolsetPrivate::BuildJsonToString(Result);
	}

	PICOUnrealBuildToolsetPrivate::RefreshBuildProcess();
	if (PICOUnrealBuildToolsetPrivate::BuildProcess.Status == TEXT("running"))
	{
		Result->SetBoolField(TEXT("launched"), false);
		Result->SetStringField(TEXT("runStatus"), TEXT("alreadyRunning"));
		Result->SetNumberField(TEXT("processId"), PICOUnrealBuildToolsetPrivate::BuildProcess.ProcessId);
		return PICOUnrealBuildToolsetPrivate::BuildJsonToString(Result);
	}

	PICOUnrealBuildToolsetPrivate::BuildProcess = {};
	PICOUnrealBuildToolsetPrivate::BuildProcess.LogFile = Plan.LogFile;
	if (!Plan.LogFile.IsEmpty())
	{
		IFileManager::Get().Delete(*Plan.LogFile, false, true);
	}

	PICOUnrealBuildToolsetPrivate::BuildProcess.Handle = FPlatformProcess::CreateProc(
		*Plan.Executable,
		*Plan.Arguments,
		false,
		true,
		true,
		&PICOUnrealBuildToolsetPrivate::BuildProcess.ProcessId,
		0,
		*Plan.WorkingDirectory,
		nullptr);
	const bool bLaunched = PICOUnrealBuildToolsetPrivate::BuildProcess.Handle.IsValid();
	PICOUnrealBuildToolsetPrivate::BuildProcess.ExpectedArtifact = Plan.ExpectedArtifact;
	PICOUnrealBuildToolsetPrivate::BuildProcess.Status = bLaunched ? TEXT("running") : TEXT("failedToStart");

	Result->SetBoolField(TEXT("launched"), bLaunched);
	Result->SetNumberField(TEXT("processId"), PICOUnrealBuildToolsetPrivate::BuildProcess.ProcessId);
	Result->SetStringField(TEXT("runStatus"), PICOUnrealBuildToolsetPrivate::BuildProcess.Status);
	Result->SetBoolField(TEXT("canCancel"), bLaunched);
	Result->SetStringField(TEXT("statusTool"), TEXT("PICOUnrealMCP.PICOUnrealBuildToolset.GetUnrealBuildAutomationStatus"));
	Result->SetStringField(TEXT("cancelTool"), TEXT("PICOUnrealMCP.PICOUnrealBuildToolset.CancelUnrealBuildAutomation"));
	return PICOUnrealBuildToolsetPrivate::BuildJsonToString(Result);
}

FString UPICOUnrealBuildToolset::GetUnrealBuildAutomationStatus()
{
	return PICOUnrealBuildToolsetPrivate::BuildJsonToString(
		PICOUnrealBuildToolsetPrivate::BuildProcessStatusJson(TEXT("GetUnrealBuildAutomationStatus")));
}

FString UPICOUnrealBuildToolset::CancelUnrealBuildAutomation()
{
	PICOUnrealBuildToolsetPrivate::RefreshBuildProcess();
	if (PICOUnrealBuildToolsetPrivate::BuildProcess.Status == TEXT("running") &&
		PICOUnrealBuildToolsetPrivate::BuildProcess.Handle.IsValid())
	{
		FPlatformProcess::TerminateProc(PICOUnrealBuildToolsetPrivate::BuildProcess.Handle, true);
		FPlatformProcess::WaitForProc(PICOUnrealBuildToolsetPrivate::BuildProcess.Handle);
		if (!PICOUnrealBuildToolsetPrivate::BuildProcess.LogFile.IsEmpty())
		{
			FFileHelper::LoadFileToString(
				PICOUnrealBuildToolsetPrivate::BuildProcess.Output,
				*PICOUnrealBuildToolsetPrivate::BuildProcess.LogFile);
		}
		FPlatformProcess::CloseProc(PICOUnrealBuildToolsetPrivate::BuildProcess.Handle);
		PICOUnrealBuildToolsetPrivate::BuildProcess.Status = TEXT("cancelled");
	}

	return PICOUnrealBuildToolsetPrivate::BuildJsonToString(
		PICOUnrealBuildToolsetPrivate::BuildProcessStatusJson(TEXT("CancelUnrealBuildAutomation")));
}

void UPICOUnrealBuildToolset::ShutdownBuildAutomation()
{
	PICOUnrealBuildToolsetPrivate::RefreshBuildProcess();
	if (PICOUnrealBuildToolsetPrivate::BuildProcess.Status == TEXT("running") &&
		PICOUnrealBuildToolsetPrivate::BuildProcess.Handle.IsValid())
	{
		FPlatformProcess::TerminateProc(PICOUnrealBuildToolsetPrivate::BuildProcess.Handle, true);
		FPlatformProcess::WaitForProc(PICOUnrealBuildToolsetPrivate::BuildProcess.Handle);
		PICOUnrealBuildToolsetPrivate::BuildProcess.Status = TEXT("terminatedOnModuleShutdown");
	}
	if (PICOUnrealBuildToolsetPrivate::BuildProcess.Handle.IsValid())
	{
		FPlatformProcess::CloseProc(PICOUnrealBuildToolsetPrivate::BuildProcess.Handle);
	}
}
