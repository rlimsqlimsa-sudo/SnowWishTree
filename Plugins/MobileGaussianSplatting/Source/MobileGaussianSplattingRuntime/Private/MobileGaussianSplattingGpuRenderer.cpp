#include "MobileGaussianSplattingGpuRenderer.h"

#include "GlobalShader.h"
#include "CommonRenderResources.h"
#include "MobileGaussianSplattingRuntime.h"
#include "PipelineStateCache.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RenderResource.h"
#include "RendererInterface.h"
#include "RHIStaticStates.h"
#include "SceneView.h"
#include "SceneTexturesConfig.h"
#include "ShaderParameterStruct.h"

int32 MobileGS_GetGpuDebugMode();
int32 MobileGS_GetSortPolicy();
float MobileGS_GetSortMinIntervalMs();
float MobileGS_GetSortViewAngleThresholdDeg();
float MobileGS_GetSortViewDistanceThreshold();
float MobileGS_GetSortActorTransformThreshold();

namespace
{
	FCriticalSection GMobileGSGpuProxyLock;
	TArray<TSharedRef<FMobileGSGpuProxyData, ESPMode::ThreadSafe>> GMobileGSGpuProxies;
	uint64 GNextMobileGSGpuProxyId = 1;

	struct FMobileGSDrawViewInfo
	{
		const FSceneView* SceneView = nullptr;
		FIntRect ViewRect;
	};

	
class FMobileGSSplatVS final : public FGlobalShader
	{
		DECLARE_GLOBAL_SHADER(FMobileGSSplatVS);
		SHADER_USE_PARAMETER_STRUCT(FMobileGSSplatVS, FGlobalShader);

		BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
			SHADER_PARAMETER_SRV(StructuredBuffer<uint>, PackedSplatWords)
			SHADER_PARAMETER_SRV(StructuredBuffer<uint>, VisibleSplatIndices)
			SHADER_PARAMETER_SRV(StructuredBuffer<uint>, SplatChunkIndices)
			SHADER_PARAMETER_SRV(StructuredBuffer<FMobileGSChunkInfo>, ChunkData)
			SHADER_PARAMETER_STRUCT_REF(FViewUniformShaderParameters, View)
			SHADER_PARAMETER(FMatrix44f, LocalToWorld)
			SHADER_PARAMETER(FMatrix44f, RevealLocalToWorld)
			SHADER_PARAMETER(float, RevealProgress)
			SHADER_PARAMETER(float, RevealFloorZ)
			SHADER_PARAMETER(uint32, VisibleOffset)
			SHADER_PARAMETER(FVector3f, AssetCenter)
			SHADER_PARAMETER(float, PackedRadiusScale)
			SHADER_PARAMETER(float, MaxProjectedRadius)
			SHADER_PARAMETER(float, MinAlpha)
			SHADER_PARAMETER(float, MinContribution)
			SHADER_PARAMETER(float, MinPixelRadius)
			SHADER_PARAMETER(float, SplatScale)
			SHADER_PARAMETER(uint32, ReferenceParityMode)
			SHADER_PARAMETER(FVector2f, ViewportSize)
			SHADER_PARAMETER(uint32, PackedSplatStrideWords)
			SHADER_PARAMETER(uint32, SourceSplatCount)
			SHADER_PARAMETER(uint32, VisibleSplatCount)
			SHADER_PARAMETER(uint32, DebugMode)
			SHADER_PARAMETER(uint32, bApplySourceToUnrealConversion)
		END_SHADER_PARAMETER_STRUCT()

		static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
		{
			return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::ES3_1);
		}
	};

	class FMobileGSSplatPS final : public FGlobalShader
	{
		DECLARE_GLOBAL_SHADER(FMobileGSSplatPS);
		SHADER_USE_PARAMETER_STRUCT(FMobileGSSplatPS, FGlobalShader);

		BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
			SHADER_PARAMETER(float, MinAlpha)
			SHADER_PARAMETER(uint32, ReferenceParityMode)
		END_SHADER_PARAMETER_STRUCT()

		static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
		{
			return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::ES3_1);
		}
	};

	IMPLEMENT_GLOBAL_SHADER(FMobileGSSplatVS, "/Plugin/MobileGaussianSplatting/MobileGSSplatRender.usf", "MainVS", SF_Vertex);
	IMPLEMENT_GLOBAL_SHADER(FMobileGSSplatPS, "/Plugin/MobileGaussianSplatting/MobileGSSplatRender.usf", "MainPS", SF_Pixel);

	BEGIN_SHADER_PARAMETER_STRUCT(FMobileGSSplatPassParameters, )
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	template <typename ElementType>
	void CreateStructuredBufferFromArray(
		FRHICommandListBase& RHICmdList,
		const TCHAR* DebugName,
		const TArray<ElementType>& Source,
		FBufferRHIRef& OutBuffer,
		FShaderResourceViewRHIRef& OutSRV)
	{
		if (Source.Num() <= 0)
		{
			return;
		}

		const uint32 Stride = sizeof(ElementType);
		const uint32 BufferBytes = Source.Num() * Stride;
		FRHIBufferCreateDesc Desc = FRHIBufferCreateDesc::Create(
			DebugName,
			BufferBytes,
			Stride,
			BUF_Static | BUF_ShaderResource | BUF_StructuredBuffer)
			.SetInitialState(ERHIAccess::SRVMask);
		OutBuffer = RHICmdList.CreateBuffer(Desc);
		void* Data = RHICmdList.LockBuffer(OutBuffer, 0, BufferBytes, RLM_WriteOnly);
		FMemory::Memcpy(Data, Source.GetData(), BufferBytes);
		RHICmdList.UnlockBuffer(OutBuffer);
		OutSRV = RHICmdList.CreateShaderResourceView(
			OutBuffer,
			FRHIViewDesc::CreateBufferSRV()
				.SetType(FRHIViewDesc::EBufferType::Structured)
				.SetStride(Stride));
	}

	void DrawGpuProxy_RenderThread(
		FRHICommandListImmediate& RHICmdList,
		const FMobileGSDrawViewInfo& ViewInfo,
		const FMobileGSGpuProxyData& ProxyData)
	{
		if (!ProxyData.HasValidCpuData() || ProxyData.RevealProgress <= 0.f)
		{
			return;
		}

		const FSceneView* SceneView = ViewInfo.SceneView;
		if (SceneView == nullptr || !SceneView->ViewUniformBuffer.IsValid())
		{
			return;
		}

		ProxyData.InitRHI(RHICmdList, *SceneView);
		if (!ProxyData.IsRHIReady())
		{
			return;
		}

		TShaderMapRef<FMobileGSSplatVS> VertexShader(GetGlobalShaderMap(GMaxRHIFeatureLevel));
		TShaderMapRef<FMobileGSSplatPS> PixelShader(GetGlobalShaderMap(GMaxRHIFeatureLevel));
		if (!VertexShader.IsValid() || !PixelShader.IsValid())
		{
			return;
		}

		FGraphicsPipelineStateInitializer GraphicsPSOInit;
		RHICmdList.ApplyCachedRenderTargets(GraphicsPSOInit);
		GraphicsPSOInit.RasterizerState = TStaticRasterizerState<FM_Solid, CM_None>::GetRHI();
		GraphicsPSOInit.DepthStencilState = TStaticDepthStencilState<false, CF_DepthNearOrEqual>::GetRHI();
		#if PLATFORM_WINDOWS
        // Desktop scene alpha is not mobile remaining transmittance.
        GraphicsPSOInit.BlendState = TStaticBlendState<CW_RGBA, BO_Add, BF_One, BF_InverseSourceAlpha, BO_Add, BF_One, BF_InverseSourceAlpha>::GetRHI();
#else
        GraphicsPSOInit.BlendState = TStaticBlendState<
			CW_RGBA, BO_Add, BF_DestAlpha, BF_One, BO_Add, BF_Zero, BF_InverseSourceAlpha
		>::GetRHI();
		#endif
        GraphicsPSOInit.PrimitiveType = PT_TriangleList;
		GraphicsPSOInit.BoundShaderState.VertexDeclarationRHI = GEmptyVertexDeclaration.VertexDeclarationRHI;
		GraphicsPSOInit.BoundShaderState.VertexShaderRHI = VertexShader.GetVertexShader();
		GraphicsPSOInit.BoundShaderState.PixelShaderRHI = PixelShader.GetPixelShader();
		SetGraphicsPipelineState(RHICmdList, GraphicsPSOInit, 0);

		const FIntRect ViewRect = ViewInfo.ViewRect;
		RHICmdList.SetViewport(ViewRect.Min.X, ViewRect.Min.Y, 0.0f, ViewRect.Max.X, ViewRect.Max.Y, 1.0f);

		FMobileGSSplatVS::FParameters VSParameters;
		const FMatrix LocalToClip = FMatrix(ProxyData.LocalToWorld) * SceneView->ViewMatrices.GetViewProjectionMatrix();
		VSParameters.PackedSplatWords = ProxyData.PackedSplatBufferSRV;
		VSParameters.VisibleSplatIndices = ProxyData.VisibleIndexBufferSRV;
		VSParameters.SplatChunkIndices = ProxyData.SplatChunkIndexBufferSRV;
		VSParameters.ChunkData = ProxyData.ChunkBufferSRV;
		VSParameters.View = SceneView->ViewUniformBuffer;
		VSParameters.LocalToWorld = FMatrix44f(LocalToClip);
		VSParameters.RevealLocalToWorld = ProxyData.LocalToWorld;
		VSParameters.RevealProgress = ProxyData.RevealProgress;
		VSParameters.RevealFloorZ = ProxyData.RevealFloorZ;
		VSParameters.AssetCenter = ProxyData.bCenterAsset ? ProxyData.AssetCenter : FVector3f::ZeroVector;
		VSParameters.PackedRadiusScale = FMath::Max(0.001f, ProxyData.PackedRadiusScale);
		VSParameters.MaxProjectedRadius = FMath::Max(1.0f, ProxyData.MaxProjectedRadius);
		VSParameters.MinAlpha = FMath::Clamp(ProxyData.MinAlpha, 0.0f, 1.0f);
		VSParameters.MinContribution = FMath::Max(0.0f, ProxyData.MinContribution);
		VSParameters.MinPixelRadius = FMath::Max(0.0f, ProxyData.MinPixelRadius);
		VSParameters.SplatScale = FMath::Clamp(ProxyData.SplatScale, 0.01f, 4.0f);
		VSParameters.ReferenceParityMode = ProxyData.ReferenceParityMode != 0 ? 1u : 0u;
		VSParameters.ViewportSize = FVector2f(
			FMath::Max(1, ViewRect.Width()),
			FMath::Max(1, ViewRect.Height()));
		VSParameters.PackedSplatStrideWords = FMath::Max(1, ProxyData.PackedSplatStrideWords);
		VSParameters.SourceSplatCount = FMath::Max(0, ProxyData.SourceSplatCount);
		VSParameters.VisibleSplatCount = FMath::Max(0, ProxyData.VisibleSplatCount);
		VSParameters.DebugMode = FMath::Max(0, MobileGS_GetGpuDebugMode());
		VSParameters.bApplySourceToUnrealConversion = ProxyData.bApplySourceToUnrealConversion ? 1u : 0u;
		VSParameters.VisibleOffset = 0;

		FMobileGSSplatPS::FParameters PSParameters;
		PSParameters.MinAlpha = FMath::Clamp(ProxyData.MinAlpha, 0.0f, 1.0f);
		PSParameters.ReferenceParityMode = ProxyData.ReferenceParityMode != 0 ? 1u : 0u;
		SetShaderParameters(RHICmdList, PixelShader, PixelShader.GetPixelShader(), PSParameters);

		RHICmdList.SetStreamSource(0, nullptr, 0);
        uint32 DrawCount=ProxyData.VisibleSplatCount;
#if PLATFORM_ANDROID
        // Use a half-space only when it encloses this eye's entire frustum.
        const FVector Eye=SceneView->ViewMatrices.GetViewOrigin();
        const FVector Forward=SceneView->GetViewDirection();
        const int32 Sector=FMath::RoundToInt(FMath::Atan2(Forward.Y,Forward.X)*4./PI)&7;
        const auto& Range=ProxyData.HeadingRanges[Sector];
        if(Range.Count && FVector::DistSquared(Eye,ProxyData.LastSortViewOrigin)<10000.) {
            const FVector Axis(FMath::Cos(Sector*PI/4.),FMath::Sin(Sector*PI/4.),0);
            const FMatrix Inv=SceneView->ViewMatrices.GetInvViewProjectionMatrix();
            bool Safe=true;
            for(int32 Corner=0;Corner<4;++Corner) {
                const FVector4 H=Inv.TransformFVector4(FVector4((Corner&1)?1.04:-1.04,(Corner&2)?1.04:-1.04,.5,1.));
                if(H.W<=0 || FVector::DotProduct(FVector(H)-Eye*H.W,Axis)<=0.) Safe=false;
            }
            if(Safe) { VSParameters.VisibleOffset=Range.Start; DrawCount=Range.Count; }
        }
#endif
        VSParameters.VisibleSplatCount=DrawCount;
        SetShaderParameters(RHICmdList, VertexShader, VertexShader.GetVertexShader(), VSParameters);
        RHICmdList.DrawIndexedPrimitive(ProxyData.IndexBuffer, 0, 0, 1024, 0, 512, (DrawCount+255)/256);
#if PLATFORM_ANDROID
        if(GFrameNumberRenderThread%180==0) UE_LOG(LogMobileGSObs,Display,TEXT("WinterBatch eye=%d drawsplats=%u batches=%u rect=%dx%d"),int32(SceneView->StereoViewIndex),DrawCount,(DrawCount+255)/256,ViewRect.Width(),ViewRect.Height());
#endif


	}
}

bool FMobileGSGpuProxyData::HasValidCpuData() const
{
	return PackedSplatWords.Num() > 0
		&& VisibleSplatIndices.Num() > 0
		&& SplatChunkIndices.Num() > 0
		&& Chunks.Num() > 0
		&& VisibleSplatCount > 0
		&& SourceSplatCount > 0;
}

bool FMobileGSGpuProxyData::IsRHIReady() const
{
	return PackedSplatBufferSRV.IsValid()
		&& VisibleIndexBufferSRV.IsValid()
		&& SplatChunkIndexBufferSRV.IsValid()
		&& ChunkBufferSRV.IsValid()
		&& IndexBuffer.IsValid();
}

void FMobileGSGpuProxyData::InitRHI(FRHICommandListBase& RHICmdList, const FSceneView& SceneView) const
{
	if (!HasValidCpuData())
	{
		return;
	}

	UpdateVisibleIndexBufferRHI(RHICmdList, SceneView);
 if (!PackedSplatBufferSRV.IsValid())
	{
		CreateStructuredBufferFromArray(RHICmdList, TEXT("MobileGS.PackedSplatWords"), PackedSplatWords, PackedSplatBuffer, PackedSplatBufferSRV);
	}

	
    if (!SplatChunkIndexBufferSRV.IsValid())
	{
		CreateStructuredBufferFromArray(RHICmdList, TEXT("MobileGS.SplatChunkIndices"), SplatChunkIndices, SplatChunkIndexBuffer, SplatChunkIndexBufferSRV);
	}
	if (!ChunkBufferSRV.IsValid())
	{
		CreateStructuredBufferFromArray(RHICmdList, TEXT("MobileGS.ChunkData"), Chunks, ChunkBuffer, ChunkBufferSRV);
	}

	if (IndexBuffer.IsValid())
	{
		return;
	}
	uint16 Indices[256*6];
    for(uint16 I=0;I<256;++I) {
        const uint16 Quad[6]={0,1,2,1,3,2};
        for(int J=0;J<6;++J) Indices[I*6+J]=4*I+Quad[J];
    }
	FRHIBufferCreateDesc IndexDesc = FRHIBufferCreateDesc::Create(
		TEXT("MobileGS.QuadIndexBuffer"),
		sizeof(Indices),
		sizeof(uint16),
		BUF_Static | BUF_IndexBuffer)
		.SetInitialState(ERHIAccess::VertexOrIndexBuffer);
	IndexBuffer = RHICmdList.CreateBuffer(IndexDesc);
	void* IndexData = RHICmdList.LockBuffer(IndexBuffer, 0, sizeof(Indices), RLM_WriteOnly);
	FMemory::Memcpy(IndexData, Indices, sizeof(Indices));
	RHICmdList.UnlockBuffer(IndexBuffer);
}

void FMobileGSGpuProxyData::UpdateVisibleIndexBufferRHI(FRHICommandListBase& RHICmdList, const FSceneView& SceneView) const
{
	if (!HasValidCpuData())
	{
		return;
	}

	// Both eyes must consume the same ordering within a frame.
	if (LastSortFrame == GFrameNumberRenderThread && VisibleIndexBufferSRV.IsValid()) return;
	const FVector ViewOrigin = SceneView.ViewMatrices.GetViewOrigin();
	const FVector ViewDirection = SceneView.GetViewDirection().GetSafeNormal();
	const FMatrix CurrentLocalToWorld(LocalToWorld);
	const int32 SortPolicy = MobileGS_GetSortPolicy();
	const double NowSeconds = FPlatformTime::Seconds();
	const double SecondsSinceLastSort = LastSortSeconds < 0.0 ? TNumericLimits<double>::Max() : NowSeconds - LastSortSeconds;
	const float MinIntervalSeconds = MobileGS_GetSortMinIntervalMs() * 0.001f;
	const double ViewDistanceDelta = FVector::Dist(ViewOrigin, LastSortViewOrigin);
	const double DirectionDot = FMath::Clamp(FVector::DotProduct(ViewDirection, LastSortViewDirection), -1.0, 1.0);
	const double ViewAngleDeltaDeg = LastSortViewDirection.IsNearlyZero()
		? 180.0
		: FMath::RadiansToDegrees(FMath::Acos(DirectionDot));
	const double ActorDistanceDelta = FVector::Dist(
		CurrentLocalToWorld.GetOrigin(),
		FMatrix(LastSortLocalToWorld).GetOrigin());
	const bool bNoBuffer = !bVisibleIndexBufferSorted || !VisibleIndexBufferSRV.IsValid();
	const bool bIntervalReady = SecondsSinceLastSort >= static_cast<double>(MinIntervalSeconds);
	const bool bRadial = ReferenceParityMode != 0 && SortPolicy == 1;
	const bool bViewThresholdExceeded =
		(!bRadial && ViewDistanceDelta >= static_cast<double>(MobileGS_GetSortViewDistanceThreshold()))
		|| (!bRadial && ViewAngleDeltaDeg >= static_cast<double>(MobileGS_GetSortViewAngleThresholdDeg()))
		|| ActorDistanceDelta >= static_cast<double>(MobileGS_GetSortActorTransformThreshold());

	bool bShouldRebuild = bNoBuffer;
	FString SortReason = bNoBuffer ? TEXT("Initial") : TEXT("Skip");
	if (!bShouldRebuild)
	{
		if (SortPolicy <= 0)
		{
			bShouldRebuild = false;
			SortReason = TEXT("ChunkOrder");
		}
		else if (SortPolicy >= 2)
		{
			bShouldRebuild = true;
			SortReason = TEXT("EveryFrame");
		}
		else if (bIntervalReady && bViewThresholdExceeded)
		{
			bShouldRebuild = true;
			SortReason = TEXT("ViewThreshold");
		}
		else
		{
			SortReason = bIntervalReady ? TEXT("BelowViewThreshold") : TEXT("MinInterval");
		}
	}

	if (!bShouldRebuild)
	{
		++SortSkipCount;
		LastSortReason = SortReason;
		return;
	}

	const double SortStartSeconds = FPlatformTime::Seconds();
	TArray<uint32> SortedVisibleSplatIndices = VisibleSplatIndices;
	
	if (SortPolicy > 0 && SplatLocalCenters.Num() >= SourceSplatCount && SortedVisibleSplatIndices.Num() > 1)
	{

        // Front-to-back accumulation uses remaining destination transmittance.
        // The upstream comparator transformed both centers on every comparison.
        struct FDepthKey { uint32 Key; uint32 Index; };
        TArray<FDepthKey> A, B;
        A.SetNumUninitialized(SortedVisibleSplatIndices.Num()); B.SetNumUninitialized(A.Num());
        const FVector LocalDepth = CurrentLocalToWorld.GetTransposed().TransformVector(ViewDirection);
        const FVector LocalEye = CurrentLocalToWorld.InverseTransformPosition(ViewOrigin);
        for (int32 I=0; I<A.Num(); ++I) {
            const uint32 Index = SortedVisibleSplatIndices[I];
            const FVector Center(SplatLocalCenters[Index]);
            const float Depth = bRadial ? FVector::DistSquared(Center,LocalEye) : FVector::DotProduct(Center, LocalDepth);
            uint32 Bits; FMemory::Memcpy(&Bits, &Depth, sizeof(Bits));
            const uint32 Ordered = (Bits & 0x80000000u) ? ~Bits : (Bits ^ 0x80000000u);
            #if PLATFORM_WINDOWS
            A[I] = {~Ordered, Index};
#else
            A[I] = {Ordered, Index};
#endif
        }
        for (uint32 Shift=0; Shift<32; Shift+=8) {
            uint32 Counts[256] = {};
            for (const auto& V:A) ++Counts[(V.Key>>Shift)&255];
            uint32 Sum=0;
            for (auto& C:Counts) { const uint32 N=C; C=Sum; Sum+=N; }
            for (const auto& V:A) B[Counts[(V.Key>>Shift)&255]++] = V;
            Swap(A,B);
        }
        for (int32 I=0; I<A.Num(); ++I) SortedVisibleSplatIndices[I]=A[I].Index;
#if PLATFORM_ANDROID
        for(auto& Range:HeadingRanges) Range={};
        if(bRadial && SourceSplatCount<=2100000) {
            // Eight overlapping subsequences of the SAME depth order. No cell regrouping.
            TArray<FVector3f> XYPad;
            XYPad.Reserve(A.Num());
            const double Scale=4.5*SplatScale*PackedRadiusScale/65535.*CurrentLocalToWorld.GetMaximumAxisScale();
            for(const auto& Entry:A) {
                const uint32* W=PackedSplatWords.GetData()+Entry.Index*PackedSplatStrideWords;
                const FVector D=CurrentLocalToWorld.TransformPosition(FVector(SplatLocalCenters[Entry.Index]))-ViewOrigin;
                XYPad.Emplace(D.X,D.Y,110.+Scale*FMath::Max3(W[1]>>16,W[2]&65535u,W[2]>>16));
            }
            // Repack GPU copies in radial order. CPU arrays stay in source order for future rebuilds.
            if(A.Num()==SourceSplatCount && PackedSplatStrideWords==6 && SplatChunkIndices.Num()==SourceSplatCount) {
                TArray<uint32> Words,ChunkIds;
                Words.SetNumUninitialized(6*A.Num());
                ChunkIds.SetNumUninitialized(A.Num());
                for(int32 I=0;I<A.Num();++I) {
                    const uint32 Id=A[I].Index;
                    FMemory::Memcpy(Words.GetData()+6*I,PackedSplatWords.GetData()+6*Id,24);
                    ChunkIds[I]=SplatChunkIndices[Id];
                    SortedVisibleSplatIndices[I]=I;
                    A[I].Index=I;
                }
                CreateStructuredBufferFromArray(RHICmdList,TEXT("Winter.Words"),Words,PackedSplatBuffer,PackedSplatBufferSRV);
                CreateStructuredBufferFromArray(RHICmdList,TEXT("Winter.ChunkIds"),ChunkIds,SplatChunkIndexBuffer,SplatChunkIndexBufferSRV);
            }
            SortedVisibleSplatIndices.Reserve(6*A.Num());
            for(int32 K=0;K<8;++K) {
                const float X=FMath::Cos(K*PI/4.),Y=FMath::Sin(K*PI/4.);
                auto& Range=HeadingRanges[K];
                Range.Start=SortedVisibleSplatIndices.Num();
                for(int32 I=0;I<A.Num();++I) {
                    const auto& P=XYPad[I];
                    if(P.X*X+P.Y*Y>=-P.Z) SortedVisibleSplatIndices.Add(A[I].Index);
                }
                Range.Count=SortedVisibleSplatIndices.Num()-Range.Start;
            }
        }
#endif
        // Destination transmittance requires global near-to-far order.
        // Partitioning sorted indices by cell moves background in front of detail.

	}

	VisibleIndexBuffer.SafeRelease();
	VisibleIndexBufferSRV.SafeRelease();
	CreateStructuredBufferFromArray(RHICmdList, TEXT("MobileGS.VisibleSplatIndices"), SortedVisibleSplatIndices, VisibleIndexBuffer, VisibleIndexBufferSRV);
	LastSortViewOrigin = ViewOrigin;
	LastSortViewDirection = ViewDirection;
	LastSortLocalToWorld = LocalToWorld;
	LastSortSeconds = NowSeconds;
	LastSortFrame = GFrameNumberRenderThread;
	LastSortMs = (FPlatformTime::Seconds() - SortStartSeconds) * 1000.0;
	LastVisibleIndexUploadBytes = static_cast<int64>(SortedVisibleSplatIndices.Num()) * sizeof(uint32);
	LastSortReason = SortReason;
	++SortRebuildCount;
	bVisibleIndexBufferSorted = true;

	UE_LOG(LogMobileGSObs, Log, TEXT("MGS-SORT-100 Policy=%d Reason=%s Rebuilds=%llu Skips=%llu VisibleSplats=%d IndexUploadBytes=%lld SortMs=%.3f ViewAngleDeltaDeg=%.3f ViewDistanceDelta=%.2f ActorDistanceDelta=%.2f"),
		SortPolicy,
		*LastSortReason,
		SortRebuildCount,
		SortSkipCount,
		VisibleSplatCount,
		LastVisibleIndexUploadBytes,
		LastSortMs,
		ViewAngleDeltaDeg,
		ViewDistanceDelta,
		ActorDistanceDelta);
}

void FMobileGSGpuProxyData::UpdateLocalToWorld_RenderThread(const FMatrix& InLocalToWorld)
{
	const FMatrix44f NewLocalToWorld(InLocalToWorld);
	LocalToWorld = NewLocalToWorld;
}

void FMobileGSGpuProxyData::ReleaseRHI()
{
	
 PackedSplatBuffer.SafeRelease();
	PackedSplatBufferSRV.SafeRelease();
	VisibleIndexBuffer.SafeRelease();
	VisibleIndexBufferSRV.SafeRelease();
	bVisibleIndexBufferSorted = false;
	SplatChunkIndexBuffer.SafeRelease();
	SplatChunkIndexBufferSRV.SafeRelease();
	ChunkBuffer.SafeRelease();
	ChunkBufferSRV.SafeRelease();
	IndexBuffer.SafeRelease();
}

int64 FMobileGSGpuProxyData::GetGpuUploadBytes() const
{
	return static_cast<int64>(PackedSplatWords.Num()) * sizeof(uint32)
		+ static_cast<int64>(VisibleSplatIndices.Num()) * sizeof(uint32)
		+ static_cast<int64>(SplatChunkIndices.Num()) * sizeof(uint32)
		+ static_cast<int64>(Chunks.Num()) * sizeof(FMobileGSGpuChunkInfo)
		+ 6 * static_cast<int64>(sizeof(uint16));
}

uint64 MobileGS_AllocateGpuProxyId()
{
	FScopeLock Lock(&GMobileGSGpuProxyLock);
	return GNextMobileGSGpuProxyId++;
}

void MobileGS_RegisterGpuProxy(const TSharedRef<FMobileGSGpuProxyData, ESPMode::ThreadSafe>& ProxyData)
{
	FScopeLock Lock(&GMobileGSGpuProxyLock);
	GMobileGSGpuProxies.AddUnique(ProxyData);
}

void MobileGS_UnregisterGpuProxy(uint64 ProxyId)
{
	TSharedPtr<FMobileGSGpuProxyData, ESPMode::ThreadSafe> RemovedProxy;
	{
		FScopeLock Lock(&GMobileGSGpuProxyLock);
		for (int32 Index = GMobileGSGpuProxies.Num() - 1; Index >= 0; --Index)
		{
			if (GMobileGSGpuProxies[Index]->ProxyId == ProxyId)
			{
				RemovedProxy = GMobileGSGpuProxies[Index];
				GMobileGSGpuProxies.RemoveAtSwap(Index, 1, EAllowShrinking::No);
				break;
			}
		}
	}

	if (RemovedProxy.IsValid())
	{
		ENQUEUE_RENDER_COMMAND(FMobileGSGpuProxyRelease)(
			[RemovedProxy](FRHICommandListImmediate& RHICmdList)
			{
				RemovedProxy->ReleaseRHI();
			});
	}
}

void MobileGS_OnPostOpaqueRender_RenderThread(FPostOpaqueRenderParameters& Parameters)
{
	if (Parameters.GraphBuilder == nullptr || Parameters.ColorTexture == nullptr)
	{
		return;
	}

	TArray<TSharedRef<FMobileGSGpuProxyData, ESPMode::ThreadSafe>> Proxies;
	{
		FScopeLock Lock(&GMobileGSGpuProxyLock);
		Proxies = GMobileGSGpuProxies;
	}

	Proxies.RemoveAll([](const auto& Proxy) { return Proxy->RevealProgress <= 0.f; });
	if (Proxies.Num() == 0)
	{
		return;
	}

	FRDGBuilder& GraphBuilder = *Parameters.GraphBuilder;
	const FMobileGSDrawViewInfo ViewInfo{
		reinterpret_cast<const FSceneView*>(Parameters.View),
		Parameters.ViewportRect
	};
	FMobileGSSplatPassParameters* PassParameters = GraphBuilder.AllocParameters<FMobileGSSplatPassParameters>();
	FRDGTextureRef Color = Parameters.ColorTexture;
	FRDGTextureRef Depth = Parameters.DepthTexture;
	// Mobile MSAA was already resolved by the base pass. Rendering into its old
	// multisample target is discarded; composite into the resolved scene instead.
	if (ViewInfo.SceneView && ViewInfo.SceneView->GetFeatureLevel() == ERHIFeatureLevel::ES3_1 && Parameters.MobileSceneTexturesUniformParams)
	{
		const auto& Mobile = Parameters.MobileSceneTexturesUniformParams->GetParameters();
		if (Mobile->SceneColorTexture && Mobile->SceneColorTexture->Desc.Extent == Color->Desc.Extent)
		{
			Color = Mobile->SceneColorTexture;
			Depth = Mobile->SceneDepthTexture;
		}
	}
	#if PLATFORM_ANDROID
	// The LDR XR base pass renders directly to the headset swapchain.
	if (ViewInfo.SceneView && ViewInfo.SceneView->Family && ViewInfo.SceneView->Family->RenderTarget)
	{
		Color = GraphBuilder.RegisterExternalTexture(CreateRenderTarget(ViewInfo.SceneView->Family->RenderTarget->GetRenderTargetTexture(), TEXT("MobileGSXRColor")));
	}
#endif
	const int32 EyeSlice = Color->Desc.ArraySize > 1 && ViewInfo.SceneView ? FMath::Max(0, ViewInfo.SceneView->StereoViewIndex) : -1;
	PassParameters->RenderTargets[0] = FRenderTargetBinding(Color, ERenderTargetLoadAction::ELoad, 0, EyeSlice);
	if (Depth != nullptr && Depth->Desc.Extent == Color->Desc.Extent && Depth->Desc.NumSamples == Color->Desc.NumSamples)
	{
		PassParameters->RenderTargets.DepthStencil = FDepthStencilBinding(
			Depth,
			ERenderTargetLoadAction::ELoad,
			ERenderTargetLoadAction::ELoad,
			FExclusiveDepthStencil::DepthRead_StencilNop);
	}

	GraphBuilder.AddPass(
		RDG_EVENT_NAME("MobileGS_GPUCompactExpansion"),
		PassParameters,
		ERDGPassFlags::Raster,
		[Proxies, ViewInfo](FRHICommandListImmediate& RHICmdList)
		{
			for (const TSharedRef<FMobileGSGpuProxyData, ESPMode::ThreadSafe>& Proxy : Proxies)
			{
				DrawGpuProxy_RenderThread(RHICmdList, ViewInfo, Proxy.Get());
			}
		});
}






