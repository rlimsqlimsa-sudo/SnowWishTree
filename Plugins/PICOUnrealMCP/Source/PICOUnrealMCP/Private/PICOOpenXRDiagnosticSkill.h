// Copyright 2024 PICO Inc. All Rights Reserved.

#pragma once

#include "ToolsetRegistry/AgentSkill.h"

#include "PICOOpenXRDiagnosticSkill.generated.h"

/**
 * Agent-facing workflow guidance for diagnosing PICO OpenXR project setup.
 */
UCLASS(MinimalAPI)
class UPICOOpenXRDiagnosticSkill : public UAgentSkill
{
	GENERATED_BODY()

public:
	UPICOOpenXRDiagnosticSkill();
};
