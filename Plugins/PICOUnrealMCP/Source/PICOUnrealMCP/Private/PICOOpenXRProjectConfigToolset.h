// Copyright 2024 PICO Inc. All Rights Reserved.

#pragma once

#include "ToolsetRegistry/ToolsetDefinition.h"

#include "PICOOpenXRProjectConfigToolset.generated.h"

/**
 * Explicit project configuration tools for PICO OpenXR setup.
 */
UCLASS(MinimalAPI)
class UPICOOpenXRProjectConfigToolset : public UToolsetDefinition
{
	GENERATED_BODY()

public:
	virtual FString GetToolsetVersion() const override
	{
		return TEXT("0.1");
	}

	/**
	 * Applies or previews the low-risk Android packaging baseline used by the PICO OpenXR workflow.
	 * @param bDryRun If true, reports the changes without writing config.
	 * @return JSON object with dry-run/apply status, config targets, previous values, and changed values.
	 */
	UFUNCTION(meta = (AICallable), Category = "PICOOpenXR|ProjectConfig")
	static FString ApplyAndroidPackagingBaseline(bool bDryRun);
};
