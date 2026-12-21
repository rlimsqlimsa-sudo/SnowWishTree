// Copyright 2024 PICO Inc. All Rights Reserved.

#include "PICOEditorRestartRecoverySkill.h"

UPICOEditorRestartRecoverySkill::UPICOEditorRestartRecoverySkill()
{
	Description = TEXT("Guide compile-driven Unreal Editor restart workflows where reflected C++ or Blueprint-facing APIs must reload and MCP reconnection needs developer confirmation.");

	Instructions = TEXT(
		"Use this skill mainly for compile-driven editor restarts: full UBT builds that cannot run while the editor is "
		"open, new or changed reflected C++ APIs such as UCLASS/USTRUCT/UENUM/UFUNCTION/UPROPERTY that Blueprints must "
		"see, Blueprint-facing component or function-library changes, stale Blueprint reflection data, or Unreal MCP "
		"disconnects after one of these editor restarts.\n\n"
		"Core rule:\n"
		"Do not restart Unreal Editor unless the restart is necessary for the current task. First decide whether the "
		"work can continue through normal MCP editor operations, asset or Blueprint edits, Project Settings changes that "
		"do not require a restart, or Live Coding for non-reflection implementation changes. Restart only when the "
		"editor must reload modules or reflection data before the next MCP step can succeed.\n"
		"Unreal MCP runs inside the Unreal Editor process. When the editor closes, the MCP server disappears and the AI "
		"client may keep a stale or missing MCP connection. Do not keep calling Unreal MCP tools while UE is closed or "
		"before the developer confirms that the client-side MCP connection has been reconnected.\n\n"
		"Required workflow:\n"
		"1. Decide whether a restart is actually required. If the task can proceed without restarting, keep using MCP and "
		"do not enter this recovery flow.\n"
		"2. Before any necessary close or restart, summarize the pending plan and tell the developer that Unreal MCP will disconnect.\n"
		"3. Prefer PICOUnrealMCP.PICOEditorLifecycleToolset.RequestEditorRestart with bDryRun=true before requesting a "
		"real restart through bDryRun=false. Use terminal build commands only for work that must run with the editor closed.\n"
		"4. After UE is closed or restarted, pause the editor-side MCP workflow. Do not call Unreal MCP tools during this "
		"gap.\n"
		"5. Ask the developer to reopen or wait for Unreal Editor, then reconnect the Unreal MCP entry in Trae settings.\n"
		"6. Present an explicit confirmation checkpoint. If the host client supports buttons or choices, use labels "
		"equivalent to 'UE has restarted; MCP is reconnected' and 'Not ready yet'. If buttons are unavailable, ask the "
		"developer to reply with the same confirmation text.\n"
		"7. Only after the developer confirms, verify the connection with list_toolsets or "
		"PICOUnrealMCP.PICOOpenXRDiagnosticToolset.GetPICOMCPCapabilities. Resume the original task only after that "
		"verification succeeds.\n\n"
		"Do not recommend replacing the direct Unreal MCP connection with a bridge unless that bridge preserves the full "
		"Unreal MCP tool schema and resources. A non-transparent bridge can hide Unreal tools from the agent and reduce "
		"tool selection quality."
	);
}
