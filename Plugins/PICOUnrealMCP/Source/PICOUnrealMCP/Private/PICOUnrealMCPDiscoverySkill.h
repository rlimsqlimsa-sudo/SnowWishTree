// Copyright 2024 PICO Inc. All Rights Reserved.

#pragma once

#include "ToolsetRegistry/AgentSkill.h"

#include "PICOUnrealMCPDiscoverySkill.generated.h"

/**
 * Agent-facing entry routing for PICO-related Unreal MCP requests.
 */
UCLASS(MinimalAPI)
class UPICOUnrealMCPDiscoverySkill : public UAgentSkill
{
	GENERATED_BODY()

public:
	UPICOUnrealMCPDiscoverySkill();
};
