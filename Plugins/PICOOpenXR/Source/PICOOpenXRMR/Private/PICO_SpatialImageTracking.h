// Copyright PICO Technology Co., Ltd. All rights reserved.
// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "PICO_MR.h"
#include "openxr/pico_spatial_image_tracking.h"

class FPICOOpenXRMRModule;

class FSpatialImageTrackingExtensionPICO : public FMixedRealityPICO
{
public:
	FSpatialImageTrackingExtensionPICO();
	virtual ~FSpatialImageTrackingExtensionPICO() override {}

	static FSpatialImageTrackingExtensionPICO* GetInstance();

	void GetRequiredExtensions(TArray<const ANSICHAR*>& OutExtensions);
	void PostGetSystem(XrInstance InInstance, XrSystemId InSystem);
	virtual void PostCreateSession(XrSession InSession) override;
	virtual void OnDestroySession(XrSession InSession) override;

	virtual bool CreateProvider(const FSenseDataProviderCreateInfoBasePICO& CreateInfo, EResultPICO& OutResult) override;

	bool CreateImageTrackingDatabase(
		const TArray<FSpatialReferenceImagePICO>& ReferenceImages,
		const FPICOPollFutureDelegate& Delegate,
		EResultPICO& OutResult);
	bool CompleteImageTrackingDatabase(const XrFutureEXT& FutureHandle, EResultPICO& OutResult);

	bool StartImageTracking(
		const FPICOPollFutureDelegate& Delegate,
		EResultPICO& OutResult);

	bool RequestSpatialImageInfos(const FPICOPollFutureDelegate& Delegate, EResultPICO& OutResult);
	bool GetSpatialImageInfos(const XrFutureEXT& FutureHandle, TArray<FSpatialImageInfoPICO>& ImageInfos, EResultPICO& OutResult);

	bool IsSupported() const { return bSupportsSpatialImageTracking; }
	void ClearImageTrackingProviderBuffer();
	bool DestroyImageTrackingDatabase(EResultPICO& OutResult);
	bool CloseImageTracking(EResultPICO& OutResult);
	bool HasPendingDatabaseFuture() const { return PendingDatabaseFuture != XR_NULL_HANDLE; }

private:
	struct FPendingImageData
	{
		TArray<uint8> Pixels;
		XrSpatialReferenceImagePlanePICO Plane{};
		XrSpatialReferenceImagePICO ReferenceImage{};
	};

	bool ConvertTextureToFormat(
		UTexture2D* Texture,
		XrSpatialReferenceImageFormatPICO Format,
		TArray<uint8>& OutPixels,
		uint32& OutWidth,
		uint32& OutHeight) const;
	void ReleasePendingImageData();

	TArray<FPendingImageData> PendingImageData;
	TArray<XrSpatialReferenceImagePICO> NativeReferenceImages;
	XrSpatialImageTrackingDatabasePICO ImageTrackingDatabase = XR_NULL_HANDLE;
	XrFutureEXT PendingDatabaseFuture = XR_NULL_HANDLE;

	mutable FCriticalSection CriticalSection;

	bool bSupportsSpatialImageTrackingEXT = false;
	bool bSupportsSpatialImageTracking = false;
	XrSystemId SystemId = XR_NULL_SYSTEM_ID;

	PFN_xrEnumerateSpatialReferenceImageFormatsPICO xrEnumerateSpatialReferenceImageFormatsPICO = nullptr;
	PFN_xrCreateSpatialImageTrackingDatabaseAsyncPICO xrCreateSpatialImageTrackingDatabaseAsyncPICO = nullptr;
	PFN_xrCreateSpatialImageTrackingDatabaseCompletePICO xrCreateSpatialImageTrackingDatabaseCompletePICO = nullptr;
	PFN_xrDestroySpatialImageTrackingDatabasePICO xrDestroySpatialImageTrackingDatabasePICO = nullptr;
};
