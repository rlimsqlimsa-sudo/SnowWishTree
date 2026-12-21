# Editor Live Coding

Unreal Live Coding is useful for short editor-side C++ iteration while the
editor is open. It is not a replacement for a clean full UBT build.

## When To Use It

Use Live Coding when UBT rejects a normal build because the editor has Live
Coding active:

```text
Unable to build while Live Coding is active.
```

In that state, an MCP workflow can ask the editor process to compile through the
native Live Coding module instead of asking the developer to press
`Ctrl+Alt+F11`.

For `PICOUnrealMCP`, use
`PICOUnrealMCP.PICOEditorLifecycleToolset.GetLiveCodingStatus` first, then
dry-run `CompileWithLiveCoding`, then call it with `bDryRun=false` only after
explicit approval.

## Boundaries

Live Coding is best for function body edits and normal iterative plugin source
changes that the current editor process can patch.

Prefer closing the editor and running a full UBT build with `-NoHotReload` when:

- adding a new module or a new reflected class that MCP must discover;
- changing reflected type layout in a way that needs a clean load;
- stale plugin binaries persist after patching;
- Live Coding reports failure, cancellation, or cannot be enabled for the
  session;
- preparing final verification before committing source changes.

After an editor restart, reconnect the MCP client before continuing tool calls.
