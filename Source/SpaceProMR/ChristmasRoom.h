#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PICO_MRTypes.h"
#include "ChristmasRoom.generated.h"
class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;
class ULaunchSpatialPlaneScanningPICO_AsyncAction;
class URequestSpatialPlanePICO_AsyncAction;
UCLASS()
class SPACEPROMR_API AChristmasRoom : public AActor {
 GENERATED_BODY()
public:
 AChristmasRoom();
 virtual void BeginPlay() override;
 virtual void Tick(float Dt) override;
 virtual void EndPlay(const EEndPlayReason::Type Reason) override;
 bool FindFloor(const FVector& Candidate,float Radius,FVector& Out) const;
 bool TracePlane(FVector Start,FVector End,FHitResult& Hit,UPrimitiveComponent* Only=nullptr) const;
 void VerifySnow(FVector Floor);
 FString ScanStatus=TEXT("LOOK AROUND TO SCAN THE FLOOR");
 void SetSnowCenter(FVector P) { SnowCenter=P; bSnow=true; }
 void HideGroundSnow();
 const TMap<FString,FSpatialPlaneInfoPICO>& DecorPlanes() const { return Planes; }
 uint32 DecorRevision=0;
private:
 struct FSnowTriangle { FVector A,B,C; float CumulativeArea; };
 TArray<FSnowTriangle> SnowRegion;
 float SnowArea=0;
 int SnowFrame=0;
 int SnowRefreshCursor=0,SnowBuildCursor=0;
 void RebuildSnowRegion();
 FVector SpawnSnow(float& FloorHeight) const;
 int SnowCoverage(FVector P,float& Lowest) const;
 UPROPERTY() ULaunchSpatialPlaneScanningPICO_AsyncAction* Launch;
 UPROPERTY() URequestSpatialPlanePICO_AsyncAction* Request;
 UPROPERTY() class UAndroidPermissionCallbackProxy* PermissionRequest;
 void StartScan();
 UFUNCTION() void PermissionsGranted(const TArray<FString>& Permissions,const TArray<bool>& Granted);
 bool bStarting=false,bWaitingPermission=false;
 UPROPERTY() TMap<FString,UProceduralMeshComponent*> Surfaces;
 TMap<FString,FSpatialPlaneInfoPICO> Planes;
 UPROPERTY() UInstancedStaticMeshComponent* Flakes;
 UPROPERTY() TArray<class UChristmasSnow*> SnowPatches;
 TArray<FVector> Positions;
 TArray<float> FlakeFloors;
 FVector SnowCenter=FVector::ZeroVector;
 bool bSnow=false,bRunning=false,bPending=false,bDesktop=false;
 bool bGroundSnowHidden=false;
 float Poll=0;
 float MeltClock=0;
 int NewPatchesThisFrame=0;
 UFUNCTION() void Started(EResultPICO Result);
 UFUNCTION() void Failed(EResultPICO Result);
 UFUNCTION() void Received(EResultPICO Result,const TArray<FSpatialPlaneInfoPICO>& Infos);
 void Deposit(const FHitResult& Hit);
};

