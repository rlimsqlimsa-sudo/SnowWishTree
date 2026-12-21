# PICO OpenXR Source Alignment

`PICOUnrealMCP` is an independent Unreal MCP plugin. It may be used with PICO
OpenXR plugin versions that are older or newer than the version used when this
knowledge base was written. Version matching is not required, but exact runtime
settings, Blueprint APIs, module names, extension paths, CVars, or implementation
details can differ between PICO OpenXR plugin versions.

When the installed PICO OpenXR plugin differs from recorded MCP knowledge, AI
agents should inspect the local PICO OpenXR plugin source directly. Treat this
knowledge base as a search and reasoning aid, then verify the corresponding
symbols and behavior in the installed plugin before giving guidance or making
changes.

The knowledge base does not attempt to record every PICO OpenXR implementation
detail. If a developer asks about a behavior that is not documented here, agents
should read the relevant local plugin code instead of stopping at "not found in
the MCP knowledge base".

If the local PICO OpenXR source conflicts with previously recorded MCP
knowledge, agents must call out the conflict explicitly. The answer should
describe the difference, cite the current source path or symbol when possible,
and state whether the conclusion follows the installed plugin source or the
earlier recorded knowledge. The current source may be the accurate behavior for
the developer's local plugin, or it may be a regression or incomplete change
that should be compared against the older record.
