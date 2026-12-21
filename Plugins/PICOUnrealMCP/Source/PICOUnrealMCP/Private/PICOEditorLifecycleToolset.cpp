// Copyright 2024 PICO Inc. All Rights Reserved.

#include "PICOEditorLifecycleToolset.h"

#if WITH_LIVE_CODING
#include "ILiveCodingModule.h"
#endif

#include "IModelContextProtocolModule.h"
#include "ISettingsEditorModule.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "ModelContextProtocolServer.h"
#include "ModelContextProtocolSettings.h"
#include "Modules/ModuleManager.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UnrealEdMisc.h"

namespace
{
FString PICOEditorLifecycleJsonToString(const TSharedRef<FJsonObject>& Object)
{
	FString Result;
	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Result);
	FJsonSerializer::Serialize(Object, Writer);
	return Result;
}

void SetPostRestartMCPRecoveryFields(const TSharedRef<FJsonObject>& Object, bool bRequiresMCPReconnect)
{
	Object->SetBoolField(TEXT("requiresMCPReconnectAfterRestart"), bRequiresMCPReconnect);
	Object->SetBoolField(TEXT("requiresUserConfirmationBeforeContinuing"), bRequiresMCPReconnect);
	if (bRequiresMCPReconnect)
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

void SetCommonLifecycleFields(const TSharedRef<FJsonObject>& Result, const FString& ToolName)
{
	Result->SetNumberField(TEXT("schemaVersion"), 1);
	Result->SetStringField(TEXT("toolset"), TEXT("PICOUnrealMCP.PICOEditorLifecycleToolset"));
	Result->SetStringField(TEXT("tool"), ToolName);
}

void SetCommonRestartFields(const TSharedRef<FJsonObject>& Result)
{
	Result->SetBoolField(TEXT("usesUnrealNativeRestartPath"), true);
	Result->SetStringField(TEXT("restartAPI"), TEXT("FUnrealEdMisc::Get().RestartEditor"));
}

void SetCommonLiveCodingFields(const TSharedRef<FJsonObject>& Result)
{
	Result->SetBoolField(TEXT("containsEditorLifecycleOperation"), true);
	Result->SetBoolField(TEXT("containsWriteOperations"), false);
	Result->SetBoolField(TEXT("usesUnrealNativeLiveCodingPath"), true);
	Result->SetStringField(TEXT("liveCodingAPI"), TEXT("ILiveCodingModule::Compile"));
	Result->SetStringField(TEXT("syncConsoleCommandEquivalent"), TEXT("LiveCoding.CompileSync"));
	Result->SetStringField(
		TEXT("fullBuildFallback"),
		TEXT("If Live Coding cannot start or the change needs a clean module load, close the editor and run Build.bat with -NoHotReload."));
	Result->SetBoolField(TEXT("newModulesOrReflectedTypesMayRequireEditorRestart"), true);
}

void SetMCPServerAutoStartFields(const TSharedRef<FJsonObject>& Result)
{
	Result->SetBoolField(TEXT("containsEditorLifecycleOperation"), false);
	Result->SetBoolField(TEXT("affectsUserEditorSettings"), true);
	Result->SetStringField(TEXT("settingsClass"), TEXT("UModelContextProtocolSettings"));
	Result->SetStringField(TEXT("configScope"), TEXT("EditorPerProjectUserSettings"));
	Result->SetStringField(TEXT("settingName"), TEXT("bAutoStartServer"));
	Result->SetStringField(TEXT("serverStartCommandLineFlag"), TEXT("-ModelContextProtocolStartServer"));
	Result->SetStringField(TEXT("deprecatedServerStartCommandLineFlag"), TEXT("-StartModelContextProtocolServer"));
	Result->SetBoolField(TEXT("stopsCurrentServer"), false);
	Result->SetBoolField(TEXT("disconnectsCurrentMCPClients"), false);
	Result->SetStringField(
		TEXT("packagingGuidance"),
		TEXT("Disable bAutoStartServer before packaging with the editor open, then re-enable it after packaging if automatic MCP startup is desired."));

	UModelContextProtocolSettings* Settings = GetMutableDefault<UModelContextProtocolSettings>();
	const bool bCommandLineForcesAutoStart = FParse::Param(FCommandLine::Get(), TEXT("ModelContextProtocolStartServer"));
	const bool bDeprecatedCommandLineForcesAutoStart = FParse::Param(FCommandLine::Get(), TEXT("StartModelContextProtocolServer"));
	Result->SetBoolField(TEXT("settingsAvailable"), Settings != nullptr);
	Result->SetBoolField(TEXT("autoStartSetting"), Settings ? Settings->bAutoStartServer : false);
	Result->SetBoolField(TEXT("commandLineForcesAutoStart"), bCommandLineForcesAutoStart);
	Result->SetBoolField(TEXT("deprecatedCommandLineForcesAutoStart"), bDeprecatedCommandLineForcesAutoStart);
	Result->SetBoolField(TEXT("effectiveAutoStart"), UE::ModelContextProtocol::ShouldAutoStartServer());
	Result->SetNumberField(TEXT("configuredServerPort"), UE::ModelContextProtocol::GetServerPortNumber());
	Result->SetStringField(TEXT("configuredServerUrlPath"), UE::ModelContextProtocol::GetServerUrlPath());

	IModelContextProtocolModule* MCPModule = IModelContextProtocolModule::Get();
	FModelContextProtocolServer* Server = MCPModule ? MCPModule->GetServer() : nullptr;
	const bool bServerRunning = Server && Server->IsServerRunning();
	Result->SetBoolField(TEXT("mcpModuleAvailable"), MCPModule != nullptr);
	Result->SetBoolField(TEXT("serverExists"), Server != nullptr);
	Result->SetBoolField(TEXT("serverRunning"), bServerRunning);
	Result->SetNumberField(TEXT("activeServerPort"), bServerRunning ? Server->GetServerPort() : 0);
}

#if WITH_LIVE_CODING
FString LiveCodingCompileResultToString(const ELiveCodingCompileResult Result)
{
	switch (Result)
	{
	case ELiveCodingCompileResult::Success:
		return TEXT("success");
	case ELiveCodingCompileResult::NoChanges:
		return TEXT("noChanges");
	case ELiveCodingCompileResult::InProgress:
		return TEXT("inProgress");
	case ELiveCodingCompileResult::CompileStillActive:
		return TEXT("compileStillActive");
	case ELiveCodingCompileResult::NotStarted:
		return TEXT("notStarted");
	case ELiveCodingCompileResult::Failure:
		return TEXT("failure");
	case ELiveCodingCompileResult::Cancelled:
		return TEXT("cancelled");
	default:
		return TEXT("unknown");
	}
}

bool IsTerminalSuccessfulLiveCodingResult(const ELiveCodingCompileResult Result)
{
	return Result == ELiveCodingCompileResult::Success
		|| Result == ELiveCodingCompileResult::NoChanges;
}

void AddLiveCodingStateFields(const TSharedRef<FJsonObject>& Result, ILiveCodingModule* LiveCoding)
{
	Result->SetBoolField(TEXT("withLiveCoding"), true);
	Result->SetBoolField(TEXT("moduleAvailable"), LiveCoding != nullptr);
	if (!LiveCoding)
	{
		Result->SetBoolField(TEXT("enabledByDefault"), false);
		Result->SetBoolField(TEXT("enabledForSession"), false);
		Result->SetBoolField(TEXT("canEnableForSession"), false);
		Result->SetBoolField(TEXT("hasStarted"), false);
		Result->SetBoolField(TEXT("isCompiling"), false);
		return;
	}

	Result->SetBoolField(TEXT("enabledByDefault"), LiveCoding->IsEnabledByDefault());
	Result->SetBoolField(TEXT("enabledForSession"), LiveCoding->IsEnabledForSession());
	Result->SetBoolField(TEXT("canEnableForSession"), LiveCoding->CanEnableForSession());
	Result->SetBoolField(TEXT("hasStarted"), LiveCoding->HasStarted());
	Result->SetBoolField(TEXT("isCompiling"), LiveCoding->IsCompiling());
	Result->SetBoolField(TEXT("automaticallyCompileNewClasses"), LiveCoding->AutomaticallyCompileNewClasses());
	Result->SetStringField(TEXT("enableErrorText"), LiveCoding->GetEnableErrorText().ToString());
}
#endif
} // namespace

FString UPICOEditorLifecycleToolset::ShowEditorRestartNotification()
{
	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	SetCommonLifecycleFields(Result, TEXT("ShowEditorRestartNotification"));
	SetCommonRestartFields(Result);
	Result->SetBoolField(TEXT("containsWriteOperations"), false);
	Result->SetBoolField(TEXT("containsEditorLifecycleOperation"), true);
	Result->SetBoolField(TEXT("requiresEditorRestart"), true);
	Result->SetBoolField(TEXT("restartRequested"), false);
	Result->SetBoolField(TEXT("notificationRequested"), true);
	SetPostRestartMCPRecoveryFields(Result, true);
	Result->SetStringField(
		TEXT("message"),
		TEXT("Requested Unreal Editor's native restart-required notification. If the developer clicks Restart Now, the MCP client must be reconnected after the editor restarts."));

	ISettingsEditorModule* SettingsEditorModule = FModuleManager::LoadModulePtr<ISettingsEditorModule>(TEXT("SettingsEditor"));
	if (!SettingsEditorModule)
	{
		Result->SetStringField(TEXT("status"), TEXT("error"));
		Result->SetStringField(TEXT("error"), TEXT("SettingsEditor module is not available, so the native restart notification could not be shown."));
		return PICOEditorLifecycleJsonToString(Result);
	}

	SettingsEditorModule->OnApplicationRestartRequired();
	Result->SetStringField(TEXT("status"), TEXT("notificationRequested"));
	return PICOEditorLifecycleJsonToString(Result);
}

FString UPICOEditorLifecycleToolset::RequestEditorRestart(bool bDryRun, bool bWarn)
{
	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	SetCommonLifecycleFields(Result, TEXT("RequestEditorRestart"));
	SetCommonRestartFields(Result);
	Result->SetBoolField(TEXT("dryRun"), bDryRun);
	Result->SetBoolField(TEXT("bWarn"), bWarn);
	Result->SetBoolField(TEXT("containsWriteOperations"), false);
	Result->SetBoolField(TEXT("containsEditorLifecycleOperation"), !bDryRun);
	Result->SetBoolField(TEXT("requiresEditorRestart"), true);
	Result->SetBoolField(TEXT("restartRequested"), false);
	Result->SetBoolField(TEXT("restartAttempted"), !bDryRun);
	Result->SetBoolField(TEXT("restartConfirmed"), false);
	Result->SetStringField(TEXT("projectFile"), FPaths::GetProjectFilePath());
	SetPostRestartMCPRecoveryFields(Result, !bDryRun);

	if (bDryRun)
	{
		Result->SetStringField(TEXT("status"), TEXT("dryRun"));
		Result->SetStringField(TEXT("message"), TEXT("Dry run only. No editor restart was requested."));
		return PICOEditorLifecycleJsonToString(Result);
	}

	Result->SetStringField(TEXT("status"), TEXT("restartAttempted"));
	Result->SetStringField(
		TEXT("message"),
		TEXT("Invoking Unreal Editor's native restart path. The API does not report whether lighting-build or save confirmation dialogs cancel the restart. Reconnect MCP only if the editor actually exits."));

	FUnrealEdMisc::Get().RestartEditor(bWarn);
	return PICOEditorLifecycleJsonToString(Result);
}

FString UPICOEditorLifecycleToolset::GetLiveCodingStatus()
{
	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	SetCommonLifecycleFields(Result, TEXT("GetLiveCodingStatus"));
	SetCommonLiveCodingFields(Result);
	Result->SetBoolField(TEXT("dryRun"), true);
	Result->SetBoolField(TEXT("compileRequested"), false);

#if WITH_LIVE_CODING
	ILiveCodingModule* LiveCoding = FModuleManager::GetModulePtr<ILiveCodingModule>(LIVE_CODING_MODULE_NAME);
	AddLiveCodingStateFields(Result, LiveCoding);
	Result->SetStringField(TEXT("status"), LiveCoding ? TEXT("available") : TEXT("moduleUnavailable"));
	if (!LiveCoding)
	{
		Result->SetStringField(TEXT("error"), TEXT("Live Coding module is not available in this editor process."));
	}
#else
	Result->SetBoolField(TEXT("withLiveCoding"), false);
	Result->SetBoolField(TEXT("moduleAvailable"), false);
	Result->SetStringField(TEXT("status"), TEXT("unsupported"));
	Result->SetStringField(TEXT("error"), TEXT("This editor build was not compiled with WITH_LIVE_CODING."));
#endif

	return PICOEditorLifecycleJsonToString(Result);
}

FString UPICOEditorLifecycleToolset::CompileWithLiveCoding(bool bDryRun, bool bWaitForCompletion, bool bShowConsole)
{
	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	SetCommonLifecycleFields(Result, TEXT("CompileWithLiveCoding"));
	SetCommonLiveCodingFields(Result);
	Result->SetBoolField(TEXT("dryRun"), bDryRun);
	Result->SetBoolField(TEXT("bWaitForCompletion"), bWaitForCompletion);
	Result->SetBoolField(TEXT("bShowConsole"), bShowConsole);
	Result->SetBoolField(TEXT("compileRequested"), false);

#if WITH_LIVE_CODING
	ILiveCodingModule* LiveCoding = FModuleManager::LoadModulePtr<ILiveCodingModule>(LIVE_CODING_MODULE_NAME);
	AddLiveCodingStateFields(Result, LiveCoding);
	if (!LiveCoding)
	{
		Result->SetStringField(TEXT("status"), TEXT("error"));
		Result->SetStringField(TEXT("error"), TEXT("Live Coding module is not available in this editor process."));
		return PICOEditorLifecycleJsonToString(Result);
	}

	if (bDryRun)
	{
		Result->SetStringField(TEXT("status"), TEXT("dryRun"));
		Result->SetStringField(
			TEXT("message"),
			TEXT("Dry run only. No Live Coding compile was requested. Call again with bDryRun=false after approval."));
		return PICOEditorLifecycleJsonToString(Result);
	}

	if (LiveCoding->IsCompiling())
	{
		Result->SetStringField(TEXT("status"), TEXT("compileAlreadyActive"));
		Result->SetStringField(TEXT("compileResult"), TEXT("compileStillActive"));
		Result->SetStringField(TEXT("message"), TEXT("A Live Coding compile is already active. Wait for it to finish before requesting another compile."));
		return PICOEditorLifecycleJsonToString(Result);
	}

	bool bEnableForSessionRequested = false;
	if (!LiveCoding->IsEnabledForSession())
	{
		if (!LiveCoding->CanEnableForSession())
		{
			Result->SetStringField(TEXT("status"), TEXT("error"));
			Result->SetStringField(TEXT("error"), LiveCoding->GetEnableErrorText().ToString());
			Result->SetStringField(TEXT("remediation"), TEXT("Close the editor and run a full UBT build with -NoHotReload, then reopen the project."));
			return PICOEditorLifecycleJsonToString(Result);
		}

		bEnableForSessionRequested = true;
		LiveCoding->EnableForSession(true);
	}

	Result->SetBoolField(TEXT("enableForSessionRequested"), bEnableForSessionRequested);
	AddLiveCodingStateFields(Result, LiveCoding);
	if (!LiveCoding->IsEnabledForSession())
	{
		Result->SetStringField(TEXT("status"), TEXT("error"));
		Result->SetStringField(TEXT("error"), LiveCoding->GetEnableErrorText().ToString());
		Result->SetStringField(TEXT("remediation"), TEXT("Live Coding could not be enabled for this session. Close the editor and run a full UBT build with -NoHotReload."));
		return PICOEditorLifecycleJsonToString(Result);
	}

	if (bShowConsole)
	{
		LiveCoding->ShowConsole();
	}

	ELiveCodingCompileResult CompileResult = ELiveCodingCompileResult::Failure;
	const ELiveCodingCompileFlags CompileFlags = bWaitForCompletion ? ELiveCodingCompileFlags::WaitForCompletion : ELiveCodingCompileFlags::None;
	const bool bAccepted = LiveCoding->Compile(CompileFlags, &CompileResult);
	Result->SetBoolField(TEXT("compileRequested"), true);
	Result->SetBoolField(TEXT("compileAccepted"), bAccepted);
	Result->SetStringField(TEXT("compileResult"), LiveCodingCompileResultToString(CompileResult));
	Result->SetBoolField(TEXT("success"), bAccepted && IsTerminalSuccessfulLiveCodingResult(CompileResult));
	Result->SetStringField(TEXT("status"), bAccepted ? LiveCodingCompileResultToString(CompileResult) : TEXT("error"));
	AddLiveCodingStateFields(Result, LiveCoding);
	if (!bAccepted || CompileResult == ELiveCodingCompileResult::Failure || CompileResult == ELiveCodingCompileResult::Cancelled)
	{
		Result->SetStringField(TEXT("remediation"), TEXT("Inspect the Live Coding console/log. If the editor process cannot patch the change, close the editor and run a full UBT build with -NoHotReload."));
	}
#else
	Result->SetBoolField(TEXT("withLiveCoding"), false);
	Result->SetBoolField(TEXT("moduleAvailable"), false);
	Result->SetStringField(TEXT("status"), TEXT("unsupported"));
	Result->SetStringField(TEXT("error"), TEXT("This editor build was not compiled with WITH_LIVE_CODING."));
#endif

	return PICOEditorLifecycleJsonToString(Result);
}

FString UPICOEditorLifecycleToolset::GetMCPServerAutoStartStatus()
{
	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	SetCommonLifecycleFields(Result, TEXT("GetMCPServerAutoStartStatus"));
	Result->SetBoolField(TEXT("dryRun"), true);
	Result->SetBoolField(TEXT("containsWriteOperations"), false);
	Result->SetBoolField(TEXT("settingChangeRequested"), false);
	SetMCPServerAutoStartFields(Result);
	Result->SetStringField(TEXT("status"), TEXT("ok"));
	return PICOEditorLifecycleJsonToString(Result);
}

FString UPICOEditorLifecycleToolset::SetMCPServerAutoStart(bool bEnableAutoStart, bool bDryRun)
{
	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	SetCommonLifecycleFields(Result, TEXT("SetMCPServerAutoStart"));
	Result->SetBoolField(TEXT("dryRun"), bDryRun);
	Result->SetBoolField(TEXT("containsWriteOperations"), !bDryRun);
	Result->SetBoolField(TEXT("requestedAutoStartSetting"), bEnableAutoStart);
	Result->SetBoolField(TEXT("settingChangeRequested"), true);
	SetMCPServerAutoStartFields(Result);

	UModelContextProtocolSettings* Settings = GetMutableDefault<UModelContextProtocolSettings>();
	if (!Settings)
	{
		Result->SetStringField(TEXT("status"), TEXT("error"));
		Result->SetStringField(TEXT("error"), TEXT("UModelContextProtocolSettings is not available."));
		return PICOEditorLifecycleJsonToString(Result);
	}

	const bool bPreviousAutoStart = Settings->bAutoStartServer;
	Result->SetBoolField(TEXT("previousAutoStartSetting"), bPreviousAutoStart);
	Result->SetBoolField(TEXT("wouldChange"), bPreviousAutoStart != bEnableAutoStart);

	if (bDryRun)
	{
		Result->SetStringField(TEXT("status"), TEXT("dryRun"));
		Result->SetStringField(
			TEXT("message"),
			bEnableAutoStart
				? TEXT("Dry run only. MCP server auto-start would be enabled for future editor/commandlet startup.")
				: TEXT("Dry run only. MCP server auto-start would be disabled for future editor/commandlet startup. The current MCP server/client connection would not be stopped."));
		return PICOEditorLifecycleJsonToString(Result);
	}

	Settings->bAutoStartServer = bEnableAutoStart;
	Settings->SaveConfig();

	SetMCPServerAutoStartFields(Result);
	Result->SetStringField(TEXT("status"), TEXT("applied"));
	Result->SetBoolField(TEXT("changed"), bPreviousAutoStart != bEnableAutoStart);
	Result->SetStringField(
		TEXT("message"),
		bEnableAutoStart
			? TEXT("Enabled MCP server auto-start. This does not start or stop the current MCP server; it affects future startup.")
			: TEXT("Disabled MCP server auto-start. This does not stop the current MCP server or disconnect current MCP clients; it prevents future commandlets/editor startups from auto-starting the server unless a command-line override is present."));
	if (!bEnableAutoStart)
	{
		Result->SetStringField(TEXT("recommendedNextAction"), TEXT("Run Android packaging with the editor open. Re-enable auto-start after packaging if the developer wants automatic MCP startup on future editor launches."));
	}
	return PICOEditorLifecycleJsonToString(Result);
}
