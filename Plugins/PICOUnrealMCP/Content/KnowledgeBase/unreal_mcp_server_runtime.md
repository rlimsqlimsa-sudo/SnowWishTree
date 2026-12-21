# Unreal MCP Server Runtime

`PICOUnrealMCP` depends on the engine Unreal MCP server being available. This is
an editor-side runtime dependency, not only a plugin descriptor dependency.

For agents to call PICO Unreal MCP toolsets, the Unreal Editor must be running
for the target project, and the engine `ModelContextProtocol` plugin must be
enabled.

## Auto Start Server

In Editor Preferences, enable the Unreal MCP server auto-start setting. This
allows the editor to start the MCP server automatically instead of requiring a
manual server start step for each session.

After enabling auto start for the first time, restart the server once. In
practice, the most reliable path is:

1. Enable the `ModelContextProtocol` plugin.
2. Enable MCP server auto start in Editor Preferences.
3. Restart the Unreal Editor once.
4. Verify MCP tool discovery from the AI client.

The restart matters because the first change to the auto-start preference may
not affect the already-running MCP server process. A fresh editor session makes
the server start with the intended preference state.

## Operational Implication

Any workflow that uses `PICOUnrealMCP` tools assumes an open editor session. If
the editor is closed, the Unreal MCP server is unavailable and AI agents cannot
query toolsets, inspect project state, or apply approved editor-side operations.

## Server And Client Connection Verification

If Unreal Editor was restarted, the Unreal MCP server may be running again while
the AI client's existing MCP connection is still stale. In that state, tool calls
from the client can fail even though the editor-side server is healthy.

Separate the problem into two layers:

- Server side:
  - The target project is open in Unreal Editor.
  - The `ModelContextProtocol` plugin is enabled.
  - The Unreal MCP server is running after the editor restart.
  - The editor log shows Unreal MCP tool registration or a lightweight MCP
    discovery call such as `list_toolsets` succeeds from a connected client.
- Client side:
  - The AI client has an active MCP client entry for the Unreal MCP endpoint.
  - The client can successfully call `list_toolsets`.

When the server side looks healthy but the client cannot call `list_toolsets`,
treat the failure as a client connection issue first, not as a
`PICOUnrealMCP` toolset registration issue.

`PICOUnrealMCP` runs inside the editor and cannot force Trae, or any other MCP
client, to reconnect from the server side. If the `unreal-mcp` connection is
already missing from the AI client, no `PICOUnrealMCP` tool can be called to
repair that missing client connection.

The recovery order should be:

1. Confirm the target project is open in Unreal Editor.
2. Confirm the Unreal MCP server is running after the editor restart.
3. Ask the developer to inspect the AI client's MCP connection state.
4. If the developer uses Trae, which is the recommended IDE for this workflow,
   ask them to open Trae settings and reconnect the Unreal MCP connection.
5. Pause the current conversation at an explicit confirmation checkpoint. When
   the client UI supports action buttons, offer:
   - `UE has restarted; MCP is reconnected`
   - `Not ready yet`
6. Continue in the same conversation only after the developer confirms that UE
   has restarted and the MCP client connection has been reconnected.
7. Verify with `list_toolsets` before continuing a PICO workflow.
8. If the client still uses a stale connection, reload the Trae window or
   restart Trae.

Only investigate `PICOUnrealMCP` registration after the AI client can
successfully list general Unreal MCP toolsets.

## Human Confirmation Checkpoint

Do not replace the direct Unreal MCP connection with a sidecar bridge unless the
bridge can preserve the full Unreal MCP tool schema and resource behavior. A
non-transparent bridge can hide editor tools from the agent and reduce tool
selection quality.

The preferred recovery model is direct Unreal MCP plus an explicit human
confirmation checkpoint. When an agent knows that the next step will close or
restart Unreal Editor, it must:

1. First decide whether restarting Unreal Editor is actually necessary.
2. Save or summarize the current plan before the editor process is closed.
3. Tell the developer that MCP calls will fail while UE is down.
4. Run only non-MCP work while UE is closed, such as a terminal build.
5. Ask the developer to reconnect the Unreal MCP entry in Trae after UE starts.
6. Wait for a developer confirmation before making another Unreal MCP call.

If the host client can render confirmation buttons, the prompt should expose
clear button labels instead of requiring a free-form reply. If button rendering
is unavailable, ask the developer to reply with the same confirmation text.

The native skill for this workflow is:

```text
/Script/PICOUnrealMCP.PICOEditorRestartRecoverySkill
```

This skill is primarily for compile-driven restart workflows: full UBT builds
that cannot run while the editor is open, newly added reflected C++ types,
changes to `UCLASS`, `USTRUCT`, `UENUM`, `UFUNCTION`, or `UPROPERTY` surfaces,
Blueprint-callable function library updates, and component changes that must be
visible to Blueprints after Unreal reloads reflection data.

Do not use this workflow for changes that can proceed without restarting UE:
ordinary MCP editor operations, asset or Blueprint graph edits, settings changes
that do not carry a restart requirement, and implementation-only C++ changes
that can be compiled through Live Coding without changing reflected APIs.

## Restart-Aware Fix Output

Any `PICOUnrealMCP` fix plan action or write tool result that requires an
Unreal Editor restart must also tell the developer that the AI client may need
to reconnect to Unreal MCP after the restart.

Structured outputs should keep this explicit instead of relying only on prose:

```json
{
  "requiresEditorRestart": true,
  "requiresMCPReconnectAfterRestart": true,
  "requiresUserConfirmationBeforeContinuing": true,
  "postRestartMCPRecovery": "After Unreal Editor restarts, reconnect the MCP client before continuing. If using Trae, reconnect the Unreal MCP connection from Trae settings, then ask the developer to confirm before making more Unreal MCP calls.",
  "userConfirmationPrompt": "Unreal Editor has restarted. Please reconnect the Unreal MCP connection, then confirm so I can continue using Unreal MCP in this same conversation.",
  "userConfirmationId": "unreal_editor_restarted_mcp_reconnected",
  "suggestedConfirmationButtons": [
    "UE has restarted; MCP is reconnected",
    "Not ready yet"
  ]
}
```

If a fix does not require an editor restart, it should still return
`requiresEditorRestart=false` and `requiresMCPReconnectAfterRestart=false` when
the tool owns a write operation. This lets agents distinguish ordinary
post-apply verification from restart-sensitive workflows.

## Editor Restart API

When a workflow needs to restart Unreal Editor from inside `PICOUnrealMCP`, use
the editor-native restart path instead of process-level scripts:

```cpp
FUnrealEdMisc::Get().RestartEditor(/*bWarn=*/false);
```

This goes through `SwitchProject`, `CLOSE_SLATE_MAINFRAME`, normal editor
shutdown, and `SpawnEditorInstance` for the current project. It also preserves
the editor's normal save prompts and shutdown behavior.

If the workflow should let the developer decide when to restart, show Unreal's
native restart-required notification instead:

```cpp
ISettingsEditorModule& SettingsEditorModule =
    FModuleManager::LoadModuleChecked<ISettingsEditorModule>("SettingsEditor");
SettingsEditorModule.OnApplicationRestartRequired();
```

The Settings Editor uses `ConfigRestartRequired=true` property metadata to show
the same notification after Project Settings changes. PICO MCP restart tools can
reuse this path for non-property workflows that still require an editor restart.
