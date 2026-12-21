// Copyright 2024 PICO Inc. All Rights Reserved.

#pragma once

#include "ToolsetRegistry/AgentSkill.h"

#include "PICOEditorRestartRecoverySkill.generated.h"

/**
 * Agent-facing workflow guidance for Unreal Editor restart and MCP reconnect recovery.
 */
UCLASS(MinimalAPI)
class UPICOEditorRestartRecoverySkill : public UAgentSkill
{
	GENERATED_BODY()

public:
	UPICOEditorRestartRecoverySkill();
};
