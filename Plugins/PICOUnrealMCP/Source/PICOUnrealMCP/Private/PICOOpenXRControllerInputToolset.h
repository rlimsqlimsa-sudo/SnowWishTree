// Copyright 2024 PICO Inc. All Rights Reserved.

#pragma once

#include "ToolsetRegistry/ToolsetDefinition.h"

#include "PICOOpenXRControllerInputToolset.generated.h"

/**
 * Project asset setup tools for PICO controller input smoke tests.
 */
UCLASS(MinimalAPI)
class UPICOOpenXRControllerInputToolset : public UToolsetDefinition
{
	GENERATED_BODY()

public:
	virtual FString GetToolsetVersion() const override
	{
		return TEXT("0.1");
	}

	/**
	 * Creates or previews a default PICO controller Enhanced Input setup for fresh projects.
	 * @param bDryRun If true, reports the assets and config changes without writing.
	 * @return JSON object with created/reused assets, mappings, config writes, and verification steps.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|ControllerInput")
	static FString ApplyPICOControllerInputTestSetup(bool bDryRun);
};
