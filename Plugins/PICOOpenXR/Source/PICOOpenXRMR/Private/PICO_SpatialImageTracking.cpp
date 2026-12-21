// Copyright PICO Technology Co., Ltd. All rights reserved.
// Copyright Epic Games, Inc. All Rights Reserved.

#include "PICO_SpatialImageTracking.h"

#include "Engine/Texture2D.h"
#include "IOpenXRHMDModule.h"
#include "PICO_MRModule.h"
#include "PICOOpenXRRuntimeSettings.h"
#include "OpenXRCore.h"

FSpatialImageTrackingExtensionPICO::FSpatialImageTrackingExtensionPICO()
{
	Type = EProviderTypePICO::Pico_Provider_Spatial_Image_Tracking;
}

FSpatialImageTrackingExtensionPICO* FSpatialImageTrackingExtensionPICO::GetInstance()
{
	return &FPICOOpenXRMRModule::Get().GetMRModuleExtension().GetSpatialImageTrackingPICO();
}

void FSpatialImageTrackingExtensionPICO::GetRequiredExtensions(TArray<const ANSICHAR*>& OutExtensions)
{
	OutExtensions.Add(XR_PICO_SPATIAL_IMAGE_TRACKING_EXTENSION_NAME);
}

void FSpatialImageTrackingExtensionPICO::PostGetSystem(XrInstance InInstance, XrSystemId InSystem)
{
	Instance = InInstance;
	SystemId = InSystem;
	bSupportsSpatialImageTrackingEXT =
		IOpenXRHMDModule::Get().IsExtensionEnabled(XR_PICO_SPATIAL_IMAGE_TRACKING_EXTENSION_NAME);

	UE_LOG(LogMRPICO, Display,
		TEXT("SpatialImageTracking PostGetSystem: ExtensionEnabled=%d SpatialSensingSupported=%d"),
		bSupportsSpatialImageTrackingEXT ? 1 : 0,
		FSpatialSensingExtensionPICO::GetInstance()->IsSupportsSpatialSensing() ? 1 : 0);

	if (!bSupportsSpatialImageTrackingEXT ||
		!FSpatialSensingExtensionPICO::GetInstance()->IsSupportsSpatialSensing())
	{
		return;
	}

	XrSystemSpatialImageTrackingPropertiesPICO Properties{
		XR_TYPE_SYSTEM_SPATIAL_IMAGE_TRACKING_PROPERTIES_PICO
	};
	XrSystemProperties SystemProperties{ XR_TYPE_SYSTEM_PROPERTIES, &Properties };
	const XrResult SystemPropertiesResult =
		xrGetSystemProperties(InInstance, InSystem, &SystemProperties);
	XR_ENSURE(SystemPropertiesResult);
	bSupportsSpatialImageTracking = Properties.supportsSpatialImageTracking == XR_TRUE;

	const XrResult EnumerateFormatsProcResult = xrGetInstanceProcAddr(
		InInstance,
		"xrEnumerateSpatialReferenceImageFormatsPICO",
		reinterpret_cast<PFN_xrVoidFunction*>(&xrEnumerateSpatialReferenceImageFormatsPICO));
	XR_ENSURE(EnumerateFormatsProcResult);
	const XrResult CreateDatabaseProcResult = xrGetInstanceProcAddr(
		InInstance,
		"xrCreateSpatialImageTrackingDatabaseAsyncPICO",
		reinterpret_cast<PFN_xrVoidFunction*>(&xrCreateSpatialImageTrackingDatabaseAsyncPICO));
	XR_ENSURE(CreateDatabaseProcResult);
	const XrResult CompleteDatabaseProcResult = xrGetInstanceProcAddr(
		InInstance,
		"xrCreateSpatialImageTrackingDatabaseCompletePICO",
		reinterpret_cast<PFN_xrVoidFunction*>(&xrCreateSpatialImageTrackingDatabaseCompletePICO));
	XR_ENSURE(CompleteDatabaseProcResult);
	const XrResult DestroyDatabaseProcResult = xrGetInstanceProcAddr(
		InInstance,
		"xrDestroySpatialImageTrackingDatabasePICO",
		reinterpret_cast<PFN_xrVoidFunction*>(&xrDestroySpatialImageTrackingDatabasePICO));
	XR_ENSURE(DestroyDatabaseProcResult);

	UE_LOG(LogMRPICO, Display,
		TEXT("SpatialImageTracking System: Supported=%d GetSystemPropertiesResult=%d "
			"EnumerateFormatsProc=%d CreateDatabaseProc=%d CompleteDatabaseProc=%d DestroyDatabaseProc=%d"),
		bSupportsSpatialImageTracking ? 1 : 0,
		SystemPropertiesResult,
		EnumerateFormatsProcResult,
		CreateDatabaseProcResult,
		CompleteDatabaseProcResult,
		DestroyDatabaseProcResult);
}

void FSpatialImageTrackingExtensionPICO::PostCreateSession(XrSession InSession)
{
	FMixedRealityPICO::PostCreateSession(InSession);

	const UPICOOpenXRRuntimeSettings* Settings = GetDefault<UPICOOpenXRRuntimeSettings>();
	UE_LOG(LogMRPICO, Display,
		TEXT("SpatialImageTracking PostCreateSession: Enabled=%d Supported=%d Mode=%d SessionValid=%d"),
		Settings && Settings->bEnableSpatialImageTracking ? 1 : 0,
		bSupportsSpatialImageTracking ? 1 : 0,
		Settings ? static_cast<int32>(Settings->SpatialImageTrackingMode) : -1,
		InSession != XR_NULL_HANDLE ? 1 : 0);
	if (!Settings || !Settings->bEnableSpatialImageTracking || !bSupportsSpatialImageTracking)
	{
		return;
	}

	FSenseDataProviderCreateInfoSpatialImageTrackingPICO CreateInfo;
	CreateInfo.TrackingMode = Settings->SpatialImageTrackingMode;

	EResultPICO Result = EResultPICO::XR_Error_Unknown_PICO;
	if (!CreateProvider(CreateInfo, Result))
	{
		UE_LOG(LogMRPICO, Error, TEXT("Create Spatial Image Tracking Provider failed: %d"), Result);
	}
	else
	{
		UE_LOG(LogMRPICO, Display,
			TEXT("Create Spatial Image Tracking Provider succeeded: ProviderValid=%d Mode=%d"),
			ProviderHandle != XR_NULL_HANDLE ? 1 : 0,
			static_cast<int32>(Settings->SpatialImageTrackingMode));
	}
}

void FSpatialImageTrackingExtensionPICO::OnDestroySession(XrSession InSession)
{
	if (InSession != Session)
	{
		return;
	}

	const bool bHasPendingDatabaseFuture = PendingDatabaseFuture != XR_NULL_HANDLE;
	EResultPICO Result = EResultPICO::XR_Error_Unknown_PICO;
	if (bHasPendingDatabaseFuture)
	{
		UE_LOG(LogMRPICO, Warning,
			TEXT("Destroying image tracking session while Database creation is pending; "
				"deferring buffer release until the session teardown completes"));
	}
	else
	{
		StopProvider(Result);
		DestroyImageTrackingDatabase(Result);
		DestroyProvider(Result);
		ClearImageTrackingProviderBuffer();
	}

	FMixedRealityPICO::OnDestroySession(InSession);

	if (bHasPendingDatabaseFuture)
	{
		ReleasePendingImageData();
		ClearImageTrackingProviderBuffer();
	}
}

bool FSpatialImageTrackingExtensionPICO::CreateProvider(
	const FSenseDataProviderCreateInfoBasePICO& CreateInfo,
	EResultPICO& OutResult)
{
	if (!bSupportsSpatialImageTracking || Session == XR_NULL_HANDLE)
	{
		OutResult = EResultPICO::XR_Error_FeatureUnsupported;
		return false;
	}

	if (ProviderHandle != XR_NULL_HANDLE)
	{
		OutResult = EResultPICO::XR_Error_LimitReached;
		return false;
	}

	if (CreateInfo.Type != EProviderTypePICO::Pico_Provider_Spatial_Image_Tracking)
	{
		OutResult = EResultPICO::XR_Error_ValidationFailure;
		return false;
	}

	const FSenseDataProviderCreateInfoSpatialImageTrackingPICO& ImageCreateInfo =
		static_cast<const FSenseDataProviderCreateInfoSpatialImageTrackingPICO&>(CreateInfo);

	XrSenseDataProviderCreateInfoSpatialImageTrackingPICO NativeCreateInfo{};
	NativeCreateInfo.type = XR_TYPE_SENSE_DATA_PROVIDER_CREATE_INFO_SPATIAL_IMAGE_TRACKING_PICO;
	NativeCreateInfo.imageTrackingMode =
		static_cast<XrSpatialImageTrackingModePICO>(ImageCreateInfo.TrackingMode);

	Type = EProviderTypePICO::Pico_Provider_Spatial_Image_Tracking;
	const XrResult Result = FSpatialSensingExtensionPICO::GetInstance()->xrCreateSenseDataProviderPICO(
		Session,
		reinterpret_cast<XrSenseDataProviderCreateInfoBaseHeaderPICO*>(&NativeCreateInfo),
		&ProviderHandle);

	OutResult = FSpatialSensingExtensionPICO::CastToPICOResult(Result);
	UE_LOG(LogMRPICO, Display,
		TEXT("xrCreateSenseDataProviderPICO(ImageTracking): Result=%d ProviderValid=%d Mode=%d"),
		Result,
		ProviderHandle != XR_NULL_HANDLE ? 1 : 0,
		static_cast<int32>(ImageCreateInfo.TrackingMode));
	if (XR_FAILED(Result))
	{
		ProviderHandle = XR_NULL_HANDLE;
		return false;
	}

	return true;
}

bool FSpatialImageTrackingExtensionPICO::ConvertTextureToFormat(
	UTexture2D* Texture,
	XrSpatialReferenceImageFormatPICO Format,
	TArray<uint8>& OutPixels,
	uint32& OutWidth,
	uint32& OutHeight) const
{
	if (!IsValid(Texture) || !Texture->GetPlatformData() || Texture->GetPlatformData()->Mips.IsEmpty())
	{
		return false;
	}

	FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
	if (Mip.SizeX == 0 || Mip.SizeY == 0)
	{
		return false;
	}

	const EPixelFormat PixelFormat = Texture->GetPixelFormat();
	if (PixelFormat != PF_B8G8R8A8 && PixelFormat != PF_R8G8B8A8)
	{
		UE_LOG(LogMRPICO, Warning,
			TEXT("Image Tracking only supports uncompressed RGBA source textures: %s"),
			*Texture->GetName());
		return false;
	}

	const bool bOutputRGB888 =
		Format == XR_SPATIAL_REFERENCE_IMAGE_FORMAT_RGB_888_PICO;
	const bool bOutputRGBA8888 =
		Format == XR_SPATIAL_REFERENCE_IMAGE_FORMAT_RGBA_8888_PICO;
	if (!bOutputRGB888 && !bOutputRGBA8888)
	{
		UE_LOG(LogMRPICO, Warning,
			TEXT("Unsupported spatial image output format: %d"),
			static_cast<int32>(Format));
		return false;
	}

	const int64 PixelCount = static_cast<int64>(Mip.SizeX) * Mip.SizeY;
	const uint8* Source = static_cast<const uint8*>(Mip.BulkData.LockReadOnly());
	if (!Source)
	{
		return false;
	}

	const int32 BytesPerPixel = bOutputRGB888 ? 3 : 4;
	OutPixels.SetNumUninitialized(PixelCount * BytesPerPixel);
	if (bOutputRGBA8888 && PixelFormat == PF_R8G8B8A8)
	{
		FMemory::Memcpy(OutPixels.GetData(), Source, OutPixels.Num());
	}
	else
	{
		for (int64 PixelIndex = 0; PixelIndex < PixelCount; ++PixelIndex)
		{
			const uint8* SourcePixel =
				static_cast<const uint8*>(Source) + PixelIndex * 4;
			uint8* DestinationPixel =
				OutPixels.GetData() + PixelIndex * BytesPerPixel;

			if (PixelFormat == PF_B8G8R8A8)
			{
				DestinationPixel[0] = SourcePixel[2];
				DestinationPixel[1] = SourcePixel[1];
				DestinationPixel[2] = SourcePixel[0];
			}
			else
			{
				DestinationPixel[0] = SourcePixel[0];
				DestinationPixel[1] = SourcePixel[1];
				DestinationPixel[2] = SourcePixel[2];
			}

			if (bOutputRGBA8888)
			{
				DestinationPixel[3] = SourcePixel[3];
			}
		}
	}
	Mip.BulkData.Unlock();

	OutWidth = Mip.SizeX;
	OutHeight = Mip.SizeY;
	return true;
}

bool FSpatialImageTrackingExtensionPICO::CreateImageTrackingDatabase(
	const TArray<FSpatialReferenceImagePICO>& ReferenceImages,
	const FPICOPollFutureDelegate& Delegate,
	EResultPICO& OutResult)
{
	if (!bSupportsSpatialImageTracking || ProviderHandle == XR_NULL_HANDLE)
	{
		OutResult = EResultPICO::XR_Error_ValidationFailure;
		return false;
	}

	if (!xrCreateSpatialImageTrackingDatabaseAsyncPICO ||
		!xrCreateSpatialImageTrackingDatabaseCompletePICO)
	{
		OutResult = EResultPICO::XR_Error_FunctionUnsupported;
		return false;
	}

	if (ReferenceImages.IsEmpty())
	{
		OutResult = EResultPICO::XR_Error_ValidationFailure;
		UE_LOG(LogMRPICO, Error, TEXT("Create Image Tracking Database failed: no reference images"));
		return false;
	}

	XrSpatialReferenceImageFormatPICO SelectedFormat =
		XR_SPATIAL_REFERENCE_IMAGE_FORMAT_RGBA_8888_PICO;

	if (xrEnumerateSpatialReferenceImageFormatsPICO)
	{
		uint32 FormatCount = 0;
		XrResult FormatResult = xrEnumerateSpatialReferenceImageFormatsPICO(
			Instance, SystemId, 0, &FormatCount, nullptr);
		if (XR_FAILED(FormatResult) || FormatCount == 0)
		{
			OutResult = FSpatialSensingExtensionPICO::CastToPICOResult(FormatResult);
			UE_LOG(LogMRPICO, Error,
				TEXT("Enumerate spatial image formats failed: Result=%d Count=%u"),
				FormatResult,
				FormatCount);
			return false;
		}

		TArray<XrSpatialReferenceImageFormatPICO> Formats;
		Formats.SetNum(FormatCount);
		FormatResult = xrEnumerateSpatialReferenceImageFormatsPICO(
			Instance, SystemId, Formats.Num(), &FormatCount, Formats.GetData());

		UE_LOG(LogMRPICO, Display,
			TEXT("Spatial image formats enumerated: Result=%d Count=%u RGBA8888Supported=%d"),
			FormatResult,
			FormatCount,
			Formats.Contains(XR_SPATIAL_REFERENCE_IMAGE_FORMAT_RGBA_8888_PICO) ? 1 : 0);

		for (uint32 FormatIndex = 0; FormatIndex < FormatCount; ++FormatIndex)
		{
			UE_LOG(LogMRPICO, Display,
				TEXT("Spatial image Runtime format[%u]=%d"),
				FormatIndex,
				static_cast<int32>(Formats[FormatIndex]));
		}

		if (XR_FAILED(FormatResult))
		{
			OutResult = FSpatialSensingExtensionPICO::CastToPICOResult(FormatResult);
			UE_LOG(LogMRPICO, Error,
				TEXT("Enumerate spatial image formats failed: Result=%d FormatCount=%u"),
				FormatResult,
				FormatCount);
			return false;
		}

		if (Formats.Contains(XR_SPATIAL_REFERENCE_IMAGE_FORMAT_RGBA_8888_PICO))
		{
			SelectedFormat = XR_SPATIAL_REFERENCE_IMAGE_FORMAT_RGBA_8888_PICO;
		}
		else if (Formats.Contains(XR_SPATIAL_REFERENCE_IMAGE_FORMAT_RGB_888_PICO))
		{
			SelectedFormat = XR_SPATIAL_REFERENCE_IMAGE_FORMAT_RGB_888_PICO;
		}
		else
		{
			OutResult = EResultPICO::XR_Error_FunctionUnsupported;
			UE_LOG(LogMRPICO, Error,
				TEXT("Runtime does not support RGBA8888 or RGB888: Result=%d FormatCount=%u"),
				FormatResult,
				FormatCount);
			return false;
		}

		UE_LOG(LogMRPICO, Display,
			TEXT("Selected spatial image format: %d"),
			static_cast<int32>(SelectedFormat));
	}

	if (PendingDatabaseFuture != XR_NULL_HANDLE || ImageTrackingDatabase != XR_NULL_HANDLE)
	{
		OutResult = EResultPICO::XR_Error_LimitReached;
		UE_LOG(LogMRPICO, Warning,
			TEXT("Create Image Tracking Database rejected: PendingFutureValid=%d DatabaseValid=%d"),
			PendingDatabaseFuture != XR_NULL_HANDLE ? 1 : 0,
			ImageTrackingDatabase != XR_NULL_HANDLE ? 1 : 0);
		return false;
	}

		UE_LOG(LogMRPICO, Display,
		TEXT("Create Image Tracking Database begin: ProviderValid=%d ImageCount=%d"),
		ProviderHandle != XR_NULL_HANDLE ? 1 : 0,
		ReferenceImages.Num());

	PendingImageData.SetNum(ReferenceImages.Num());
	NativeReferenceImages.SetNum(ReferenceImages.Num());

	for (int32 Index = 0; Index < ReferenceImages.Num(); ++Index)
	{
		const FSpatialReferenceImagePICO& Source = ReferenceImages[Index];
		uint32 Width = 0;
		uint32 Height = 0;
		if (Source.PhysicalWidthMeters <= 0.0f ||
			!ConvertTextureToFormat(
				Source.Image,
				SelectedFormat,
				PendingImageData[Index].Pixels,
				Width,
				Height))
		{
			UE_LOG(LogMRPICO, Error,
				TEXT("Reference image[%d] validation failed: Texture=%s PhysicalWidthMeters=%.4f"),
				Index,
				Source.Image ? *Source.Image->GetName() : TEXT("null"),
				Source.PhysicalWidthMeters);
			ReleasePendingImageData();
			OutResult = EResultPICO::XR_Error_ValidationFailure;
			return false;
		}
		FPendingImageData& ImageData = PendingImageData[Index];
		const int32 BytesPerPixel =
			SelectedFormat == XR_SPATIAL_REFERENCE_IMAGE_FORMAT_RGB_888_PICO ? 3 : 4;
		ImageData.Plane.bufferSize = ImageData.Pixels.Num();
		ImageData.Plane.buffer = ImageData.Pixels.GetData();
		ImageData.Plane.rowStride = Width * BytesPerPixel;
		ImageData.Plane.pixelStride = BytesPerPixel;

		ImageData.ReferenceImage.type = XR_TYPE_SPATIAL_REFERENCE_IMAGE_PICO;
		ImageData.ReferenceImage.width = Width;
		ImageData.ReferenceImage.height = Height;
		ImageData.ReferenceImage.format = SelectedFormat;
		ImageData.ReferenceImage.planeCount = 1;
		ImageData.ReferenceImage.planes = &ImageData.Plane;
		ImageData.ReferenceImage.imageSize.physicalWidth = Source.PhysicalWidthMeters;
		ImageData.ReferenceImage.staticOptimization.optimizeForStaticImage =
			Source.bOptimizeForStaticImage ? XR_TRUE : XR_FALSE;
		NativeReferenceImages[Index] = ImageData.ReferenceImage;
		UE_LOG(LogMRPICO, Display,
			TEXT("Reference image[%d]: Texture=%s Size=%ux%u PhysicalWidth=%.4fm "
				"Format=%d PlaneCount=%u BufferSize=%u RowStride=%u PixelStride=%u "
				"StaticOptimization=%d"),
			Index,
			Source.Image ? *Source.Image->GetName() : TEXT("null"),
			Width,
			Height,
			Source.PhysicalWidthMeters,
			static_cast<int32>(SelectedFormat),
			ImageData.ReferenceImage.planeCount,
			ImageData.Plane.bufferSize,
			ImageData.Plane.rowStride,
			ImageData.Plane.pixelStride,
			Source.bOptimizeForStaticImage ? 1 : 0);
	}

	XrSpatialImageTrackingDatabaseCreateInfoPICO CreateInfo{};
	CreateInfo.type = XR_TYPE_SPATIAL_IMAGE_TRACKING_DATABASE_CREATE_INFO_PICO;
	CreateInfo.spatialReferenceImageCount = NativeReferenceImages.Num();
	CreateInfo.spatialReferenceImages = NativeReferenceImages.GetData();

	const XrResult Result = xrCreateSpatialImageTrackingDatabaseAsyncPICO(
		ProviderHandle,
		&CreateInfo,
		&PendingDatabaseFuture);
	OutResult = FSpatialSensingExtensionPICO::CastToPICOResult(Result);
	UE_LOG(LogMRPICO, Display,
		TEXT("xrCreateSpatialImageTrackingDatabaseAsyncPICO: Result=%d FutureValid=%d ImageCount=%d"),
		Result,
		PendingDatabaseFuture != XR_NULL_HANDLE ? 1 : 0,
		NativeReferenceImages.Num());

	if (XR_FAILED(Result) || PendingDatabaseFuture == XR_NULL_HANDLE)
	{
		PendingDatabaseFuture = XR_NULL_HANDLE;
		ReleasePendingImageData();
		return false;
	}

	if (!FSpatialSensingExtensionPICO::GetInstance()->AddPollFutureRequirement(PendingDatabaseFuture, Delegate))
	{
		OutResult = EResultPICO::XR_Error_RuntimeFailure;
		UE_LOG(LogMRPICO, Error,
			TEXT("Register Database Future polling failed: FutureValid=%d"),
			PendingDatabaseFuture != XR_NULL_HANDLE ? 1 : 0);
		PendingDatabaseFuture = XR_NULL_HANDLE;
		ReleasePendingImageData();
		return false;
	}

	return true;
}

bool FSpatialImageTrackingExtensionPICO::StartImageTracking(
	const FPICOPollFutureDelegate& Delegate,
	EResultPICO& OutResult)
{
	return StartProvider(Delegate, OutResult);
}

bool FSpatialImageTrackingExtensionPICO::CompleteImageTrackingDatabase(
	const XrFutureEXT& FutureHandle,
	EResultPICO& OutResult)
{
	if (!xrCreateSpatialImageTrackingDatabaseCompletePICO ||
		FutureHandle == XR_NULL_HANDLE ||
		FutureHandle != PendingDatabaseFuture)
	{
		OutResult = EResultPICO::XR_Error_HandleInvalid;
		return false;
	}

	XrCreateSpatialImageTrackingDatabaseCompletionPICO Completion{};
	Completion.type = XR_TYPE_CREATE_SPATIAL_IMAGE_TRACKING_DATABASE_COMPLETION_PICO;
	const XrResult Result = xrCreateSpatialImageTrackingDatabaseCompletePICO(
		ProviderHandle, FutureHandle, &Completion);
	OutResult = FSpatialSensingExtensionPICO::CastToPICOResult(Result);
	UE_LOG(LogMRPICO, Display,
		TEXT("xrCreateSpatialImageTrackingDatabaseCompletePICO: CallResult=%d FutureResult=%d "
			"FutureValid=%d DatabaseValid=%d"),
		Result,
		Completion.futureResult,
		FutureHandle != XR_NULL_HANDLE ? 1 : 0,
		Completion.database != XR_NULL_HANDLE ? 1 : 0);
	PendingDatabaseFuture = XR_NULL_HANDLE;

	if (XR_FAILED(Result) || XR_FAILED(Completion.futureResult))
	{
		if (XR_SUCCEEDED(Result))
		{
			OutResult = FSpatialSensingExtensionPICO::CastToPICOResult(Completion.futureResult);
		}
		ReleasePendingImageData();
		return false;
	}

	ImageTrackingDatabase = Completion.database;
	ReleasePendingImageData();
	OutResult = EResultPICO::XR_Success;
	UE_LOG(LogMRPICO, Display,
		TEXT("Image Tracking Database ready: DatabaseValid=%d"),
		ImageTrackingDatabase != XR_NULL_HANDLE ? 1 : 0);
	return ImageTrackingDatabase != XR_NULL_HANDLE;
}

bool FSpatialImageTrackingExtensionPICO::RequestSpatialImageInfos(
	const FPICOPollFutureDelegate& Delegate,
	EResultPICO& OutResult)
{
	if (!bSupportsSpatialImageTracking || !IsRunning())
	{
		OutResult = EResultPICO::XR_Error_ValidationFailure;
		return false;
	}

	XrSenseDataQueryInfoPICO QueryInfo{};
	QueryInfo.type = XR_TYPE_SENSE_DATA_QUERY_INFO_PICO;

	XrFutureEXT Future = XR_NULL_HANDLE;
	const XrResult Result = FSpatialSensingExtensionPICO::GetInstance()->xrQuerySenseDataAsyncPICO(
		ProviderHandle, &QueryInfo, &Future);
	OutResult = FSpatialSensingExtensionPICO::CastToPICOResult(Result);
	UE_LOG(LogMRPICO, Verbose,
		TEXT("xrQuerySenseDataAsyncPICO(ImageTracking): Result=%d FutureValid=%d "
			"ProviderValid=%d DatabaseValid=%d"),
		Result,
		Future != XR_NULL_HANDLE ? 1 : 0,
		ProviderHandle != XR_NULL_HANDLE ? 1 : 0,
		ImageTrackingDatabase != XR_NULL_HANDLE ? 1 : 0);
	if (XR_FAILED(Result))
	{
		return false;
	}

	return FSpatialSensingExtensionPICO::GetInstance()->AddPollFutureRequirement(Future, Delegate);
}

bool FSpatialImageTrackingExtensionPICO::GetSpatialImageInfos(
	const XrFutureEXT& FutureHandle,
	TArray<FSpatialImageInfoPICO>& ImageInfos,
	EResultPICO& OutResult)
{
	if (!bSupportsSpatialImageTracking)
	{
		OutResult = EResultPICO::XR_Error_FeatureUnsupported;
		return false;
	}

	FScopeLock Lock(&CriticalSection);
	FSenseDataQueryCompletionPICO Completion;
	if (!FSpatialSensingExtensionPICO::GetInstance()->QuerySenseDataComplete(
		ProviderHandle, FutureHandle, Completion, OutResult) ||
		PXR_FAILURE(Completion.FutureResult))
	{
		if (PXR_FAILURE(Completion.FutureResult))
		{
			OutResult = Completion.FutureResult;
		}
		return false;
	}

	if (Completion.SnapShotHandle == XR_NULL_HANDLE)
	{
		OutResult = EResultPICO::XR_Error_HandleInvalid;
		return false;
	}

	FQueriedSenseDataPICO QueriedData;
	if (!FSpatialSensingExtensionPICO::GetInstance()->GetQueriedSenseData(
		ProviderHandle, Completion.SnapShotHandle, QueriedData, OutResult))
	{
		return false;
	}

	UE_LOG(LogMRPICO, Verbose,
		TEXT("QuerySenseDataComplete(ImageTracking): FutureValid=%d FutureResult=%d "
			"SnapshotValid=%d EntityCount=%d"),
		FutureHandle != XR_NULL_HANDLE ? 1 : 0,
		Completion.FutureResult,
		Completion.SnapShotHandle != XR_NULL_HANDLE ? 1 : 0,
		QueriedData.QueriedSpatialEntityInfos.Num());

	ImageInfos.Empty();

	for (const XrSpatialEntityStatePICO& EntityInfo : QueriedData.QueriedSpatialEntityInfos)
	{
		if (!EntityInfo.entity)
		{
			continue;
		}

		XrSpatialEntityImageTrackingGetInfoPICO GetInfo{};
		GetInfo.type = XR_TYPE_SPATIAL_ENTITY_IMAGE_TRACKING_GET_INFO_PICO;
		GetInfo.entity = EntityInfo.entity;
		GetInfo.componentType = XR_SPATIAL_ENTITY_COMPONENT_TYPE_IMAGE_TRACKING_PICO;

		XrSpatialEntityComponentDataImageTrackingPICO ComponentData{};
		ComponentData.type = XR_TYPE_SPATIAL_ENTITY_COMPONENT_DATA_IMAGE_TRACKING_PICO;
		ComponentData.data.imageTrackingDatabase = XR_NULL_HANDLE;
		ComponentData.data.referenceImageIndex = 0;

		const XrResult ComponentResult =
			FSpatialSensingExtensionPICO::GetInstance()->xrGetSpatialEntityComponentDataPICO(
				Completion.SnapShotHandle,
				reinterpret_cast<XrSpatialEntityComponentGetInfoBaseHeaderPICO*>(&GetInfo),
				reinterpret_cast<XrSpatialEntityComponentDataBaseHeaderPICO*>(&ComponentData));
		if (XR_FAILED(ComponentResult))
		{
			OutResult = FSpatialSensingExtensionPICO::CastToPICOResult(ComponentResult);
			UE_LOG(LogMRPICO, Warning,
				TEXT("Image entity component query failed: EntityValid=%d Result=%d"),
				EntityInfo.entity != 0 ? 1 : 0,
				ComponentResult);
			continue;
		}
		if (ComponentData.data.imageTrackingDatabase != ImageTrackingDatabase)
		{
			UE_LOG(LogMRPICO, Verbose,
				TEXT("Ignoring image entity from another Database: EntityValid=%d "
					"EntityDatabaseValid=%d CurrentDatabaseValid=%d"),
				EntityInfo.entity != 0 ? 1 : 0,
				ComponentData.data.imageTrackingDatabase != XR_NULL_HANDLE ? 1 : 0,
				ImageTrackingDatabase != XR_NULL_HANDLE ? 1 : 0);
			continue;
		}

		FSpatialImageInfoPICO Info;
		Info.UUID = EntityInfo.uuid.data;
		Info.ReferenceImageIndex = static_cast<int32>(ComponentData.data.referenceImageIndex);
		Info.UpdateTime = static_cast<int64>(EntityInfo.lastUpdateTime);

		FTransform ImagePose;
		XrSpaceLocationFlags LocationFlags = 0;
		if (!FSpatialSensingExtensionPICO::GetInstance()->GetSpatialEntityLocation(
			Completion.SnapShotHandle, EntityInfo.entity, ImagePose, OutResult, &LocationFlags))
		{
			UE_LOG(LogMRPICO, Warning,
				TEXT("Image entity location query failed: EntityValid=%d Result=%d"),
				EntityInfo.entity != 0 ? 1 : 0,
				OutResult);
			continue;
		}

		Info.LocationStatus.bPositionValid =
			(LocationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) != 0;
		Info.LocationStatus.bOrientationValid =
			(LocationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT) != 0;
		Info.LocationStatus.bPositionTracked =
			(LocationFlags & XR_SPACE_LOCATION_POSITION_TRACKED_BIT) != 0;
		Info.LocationStatus.bOrientationTracked =
			(LocationFlags & XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT) != 0;
		Info.bPoseValid = Info.LocationStatus.bPositionValid && Info.LocationStatus.bOrientationValid;
		if (Info.bPoseValid)
		{
			Info.ImagePose = ImagePose;
		}

		EResultPICO BoundingBoxResult = EResultPICO::XR_Error_Unknown_PICO;
		Info.bHasBoundingBox2D =
			FSpatialSensingExtensionPICO::GetInstance()->GetSpatialEntityBoundary2D(
				Completion.SnapShotHandle,
				EntityInfo.entity,
				Info.BoundingBox2D,
				BoundingBoxResult);

		if (!Info.bHasBoundingBox2D)
		{
			UE_LOG(LogMRPICO, Verbose,
				TEXT("Image entity BoundingBox2D unavailable: UUID=%s Result=%d"),
				*Info.UUID.ToString(),
				BoundingBoxResult);
		}
		else
		{
			UE_LOG(LogMRPICO, Verbose,
				TEXT("Image entity BoundingBox2D: UUID=%s CenterUECentimeters=(%.4f,%.4f,%.4f) "
					"ExtentUECentimeters=(%.4f,%.4f)"),
				*Info.UUID.ToString(),
				Info.BoundingBox2D.Center.X,
				Info.BoundingBox2D.Center.Y,
				Info.BoundingBox2D.Center.Z,
				Info.BoundingBox2D.Extent.Width,
				Info.BoundingBox2D.Extent.Height);
		}

		UE_LOG(LogMRPICO, Verbose,
			TEXT("Image entity: UUID=%s EntityValid=%d ReferenceImageIndex=%d "
				"UpdateTime=%lld HasBoundingBox2D=%d"),
			*Info.UUID.ToString(),
			EntityInfo.entity != 0 ? 1 : 0,
			Info.ReferenceImageIndex,
			Info.UpdateTime,
			Info.bHasBoundingBox2D ? 1 : 0);
		ImageInfos.Add(Info);
	}

	const bool bDestroyed = FSpatialSensingExtensionPICO::GetInstance()->DestroySenseDataQueryResult(
		Completion.SnapShotHandle, OutResult);
	UE_LOG(LogMRPICO, Verbose,
		TEXT("Image tracking query result: ImageInfoCount=%d DestroySnapshot=%d Result=%d"),
		ImageInfos.Num(),
		bDestroyed ? 1 : 0,
		OutResult);
	return bDestroyed;
}

bool FSpatialImageTrackingExtensionPICO::DestroyImageTrackingDatabase(EResultPICO& OutResult)
{
	if (PendingDatabaseFuture != XR_NULL_HANDLE)
	{
		OutResult = EResultPICO::XR_Error_LimitReached;
		UE_LOG(LogMRPICO, Warning,
			TEXT("Destroy Image Tracking Database rejected: pending FutureValid=%d"),
			PendingDatabaseFuture != XR_NULL_HANDLE ? 1 : 0);
		return false;
	}

	if (ImageTrackingDatabase == XR_NULL_HANDLE)
	{
		OutResult = EResultPICO::XR_Success;
	UE_LOG(LogMRPICO, Verbose, TEXT("Destroy Image Tracking Database skipped: no Database"));
		return true;
	}

	if (!xrDestroySpatialImageTrackingDatabasePICO)
	{
		OutResult = EResultPICO::XR_Error_FunctionUnsupported;
		return false;
	}

	const XrResult Result = xrDestroySpatialImageTrackingDatabasePICO(ImageTrackingDatabase);
	OutResult = FSpatialSensingExtensionPICO::CastToPICOResult(Result);
	UE_LOG(LogMRPICO, Display,
		TEXT("xrDestroySpatialImageTrackingDatabasePICO: Result=%d DatabaseValid=%d"),
		Result,
		ImageTrackingDatabase != XR_NULL_HANDLE ? 1 : 0);
	if (XR_SUCCEEDED(Result))
	{
		ImageTrackingDatabase = XR_NULL_HANDLE;
	}
	return XR_SUCCEEDED(Result);
}

bool FSpatialImageTrackingExtensionPICO::CloseImageTracking(EResultPICO& OutResult)
{
	if (PendingDatabaseFuture != XR_NULL_HANDLE)
	{
		OutResult = EResultPICO::XR_Error_LimitReached;
		UE_LOG(LogMRPICO, Warning,
			TEXT("Close Image Tracking rejected: Database creation pending FutureValid=%d"),
			PendingDatabaseFuture != XR_NULL_HANDLE ? 1 : 0);
		return false;
	}

	if (!StopProvider(OutResult))
	{
		return false;
	}

	if (!DestroyImageTrackingDatabase(OutResult))
	{
		return false;
	}

	ClearImageTrackingProviderBuffer();
	OutResult = EResultPICO::XR_Success;
	UE_LOG(LogMRPICO, Display, TEXT("Close Image Tracking succeeded"));
	return true;
}

void FSpatialImageTrackingExtensionPICO::ReleasePendingImageData()
{
	PendingImageData.Empty();
	NativeReferenceImages.Empty();
	PendingDatabaseFuture = XR_NULL_HANDLE;
}

void FSpatialImageTrackingExtensionPICO::ClearImageTrackingProviderBuffer()
{
	FScopeLock Lock(&CriticalSection);
	if (PendingDatabaseFuture != XR_NULL_HANDLE)
	{
		UE_LOG(LogMRPICO, Warning,
			TEXT("Keeping pending spatial image tracking buffers alive until Database creation completes"));
		return;
	}
	ReleasePendingImageData();
}
