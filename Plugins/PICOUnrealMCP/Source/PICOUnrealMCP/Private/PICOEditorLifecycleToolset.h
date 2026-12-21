// Copyright 2024 PICO Inc. All Rights Reserved.

#pragma once

#include "ToolsetRegistry/ToolsetDefinition.h"

#include "PICOEditorLifecycleToolset.generated.h"

/**
 * General Unreal Editor lifecycle tools for MCP workflows.
 */
UCLASS(MinimalAPI)
class UPICOEditorLifecycleToolset : public UToolsetDefinition
{
	GENERATED_BODY()

public:
	virtual FString GetToolsetVersion() const override
	{
		return TEXT("0.1");
	}

	/**
	 * Shows Unreal Editor's native restart-required notification.
	 * @return JSON object describing notification state and post-restart MCP recovery expectations.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|EditorLifecycle")
	static FString ShowEditorRestartNotification();

	/**
	 * Requests an Unreal Editor restart through the editor's native restart path.
	 * @param bDryRun If true, reports the restart plan without restarting the editor.
	 * @param bWarn If true, lets Unreal show its restart confirmation warning before closing.
	 * @return JSON object describing restart request state and post-restart MCP recovery expectations.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|EditorLifecycle")
	static FString RequestEditorRestart(bool bDryRun, bool bWarn);

	/**
	 * Reports the current Unreal Live Coding state for editor-side MCP build workflows.
	 * @return JSON object describing Live Coding availability, session state, and safe next actions.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|EditorLifecycle")
	static FString GetLiveCodingStatus();

	/**
	 * Triggers Unreal Live Coding compile from the current editor process.
	 * @param bDryRun If true, reports the compile plan without starting compilation.
	 * @param bWaitForCompletion If true, waits until Live Coding reports a terminal result.
	 * @param bShowConsole If true, opens the native Live Coding console before compiling.
	 * @return JSON object describing compile request state and result.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|EditorLifecycle")
	static FString CompileWithLiveCoding(bool bDryRun, bool bWaitForCompletion, bool bShowConsole);

	/**
	 * Reports Unreal MCP server auto-start settings and the current server runtime state.
	 * @return JSON object describing bAutoStartServer, command-line overrides, and whether the MCP server is currently running.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|EditorLifecycle")
	static FString GetMCPServerAutoStartStatus();

	/**
	 * Enables or disables Unreal MCP server auto-start without starting or stopping the current server.
	 * @param bEnableAutoStart Desired bAutoStartServer setting.
	 * @param bDryRun If true, reports the setting change without saving it.
	 * @return JSON object describing the requested setting change and packaging implications.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|EditorLifecycle")
	static FString SetMCPServerAutoStart(bool bEnableAutoStart, bool bDryRun);
};
