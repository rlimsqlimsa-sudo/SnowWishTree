#include "ChristmasRoom.h"
#include "ChristmasSnow.h"
#include "ChristmasSnowMath.h"
#include "PICO_MRAsyncActions.h"
#include "PICO_MRFunctionLibrary.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "HeadMountedDisplayFunctionLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "AndroidPermissionFunctionLibrary.h"
#include "AndroidPermissionCallbackProxy.h"

AChristmasRoom::AChristmasRoom() {
 PrimaryActorTick.bCanEverTick=true;
 PrimaryActorTick.TickInterval=1.f/30.f;
 RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
 Flakes=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Snowflakes"));
 Flakes->SetupAttachment(RootComponent); Flakes->SetCollisionEnabled(ECollisionEnabled::NoCollision); Flakes->SetCastShadow(false);
}
void AChristmasRoom::BeginPlay() {
 Super::BeginPlay();
 Flakes->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
 Flakes->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Christmas/WillowBoxArt/M_SoftColor.M_SoftColor")));
 for(int i=0;i<160;++i) { Positions.Add(FVector::ZeroVector); FlakeFloors.Add(0); Flakes->AddInstance(FTransform(FQuat::Identity,FVector::ZeroVector,FVector::ZeroVector)); }
#if PLATFORM_WINDOWS
 bDesktop=true; // PC streaming does not require Android scene permissions.
#else
 bDesktop=!UHeadMountedDisplayFunctionLibrary::IsHeadMountedDisplayEnabled();
#endif
 if(bDesktop) {
  ScanStatus=TEXT("DESKTOP PREVIEW - SIMULATED FLOOR");
  auto* Floor=NewObject<UStaticMeshComponent>(this); AddInstanceComponent(Floor); Floor->SetupAttachment(RootComponent);
  Floor->ComponentTags.Add(TEXT("ChristmasFloor"));
  Floor->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"))); Floor->SetRelativeLocation(FVector(0,0,-2)); Floor->SetRelativeScale3D(FVector(10,10,.04)); Floor->SetVisibility(false); Floor->RegisterComponent();
  Floor->SetCollisionEnabled(ECollisionEnabled::QueryOnly); Floor->SetCollisionResponseToAllChannels(ECR_Ignore); Floor->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block); return;
 }
 StartScan();
}
void AChristmasRoom::StartScan() {
 if(bStarting || bRunning) return;
#if PLATFORM_ANDROID
 if(!bWaitingPermission) {
  TArray<FString> Missing;
  for(const TCHAR* Permission:{TEXT("com.picovr.permission.SPATIAL_DATA"),TEXT("com.picovr.permission.HAND_TRACKING")}) if(!UAndroidPermissionFunctionLibrary::CheckPermission(Permission)) Missing.Add(Permission);
  if(Missing.Num()) {
   bWaitingPermission=true; ScanStatus=TEXT("ALLOW SPATIAL DATA TO SCAN YOUR ROOM");
   PermissionRequest=UAndroidPermissionFunctionLibrary::AcquirePermissions(Missing);
   PermissionRequest->OnPermissionsGrantedDynamicDelegate.AddUniqueDynamic(this,&AChristmasRoom::PermissionsGranted);
   return;
  }
 }
 if(!UAndroidPermissionFunctionLibrary::CheckPermission(TEXT("com.picovr.permission.SPATIAL_DATA"))) return;
#endif
 bStarting=true; bWaitingPermission=false;
 Launch=ULaunchSpatialPlaneScanningPICO_AsyncAction::LaunchSpatialPlaneScanningPICO_Async();
 Launch->OnSuccess.AddDynamic(this,&AChristmasRoom::Started); Launch->OnFailure.AddDynamic(this,&AChristmasRoom::Failed); Launch->Activate();
}
void AChristmasRoom::PermissionsGranted(const TArray<FString>& Permissions,const TArray<bool>& Granted) {
 if(PermissionRequest) PermissionRequest->OnPermissionsGrantedDynamicDelegate.RemoveAll(this);
 if(UAndroidPermissionFunctionLibrary::CheckPermission(TEXT("com.picovr.permission.SPATIAL_DATA"))) StartScan();
 else ScanStatus=TEXT("SPATIAL DATA DENIED - ENABLE IT IN APP PERMISSIONS");
}
void AChristmasRoom::Started(EResultPICO Result) { bStarting=false; bRunning=true; Poll=1; ScanStatus=TEXT("LOOK AROUND TO SCAN THE FLOOR"); }
void AChristmasRoom::Failed(EResultPICO Result) {
 bPending=false; bStarting=false; ScanStatus=Result==EResultPICO::XR_Error_Permission_Insufficient_PICO?TEXT("ALLOW SPATIAL DATA IN APP PERMISSIONS"):FString::Printf(TEXT("ROOM SCAN ERROR %d"),int(Result));
 UE_LOG(LogTemp,Warning,TEXT("Christmas room scan failed: %d"),int(Result));
}
void AChristmasRoom::Received(EResultPICO Result,const TArray<FSpatialPlaneInfoPICO>& Infos) {
 bPending=false;
 for(const auto& P:Infos) {
  FString Key=P.UUID.ToString();
  if(P.State==ESpatialMeshStatePICO::Removed) {
   if(auto** C=Surfaces.Find(Key)) {
    for(int I=SnowPatches.Num()-1;I>=0;--I) if(SnowPatches[I]->Support.Get()==*C) { SnowPatches[I]->DestroyComponent(); SnowPatches.RemoveAt(I); }
    (*C)->DestroyComponent();
   }
   Surfaces.Remove(Key); if(Planes.Remove(Key)) ++DecorRevision; continue;
  }
  if(P.State==ESpatialMeshStatePICO::Stable && Surfaces.Contains(Key)) continue;
  if(P.Vertices.Num()<3 || P.Indices.Num()<3) continue;
  bool Valid=true; for(int I:P.Indices) if(!P.Vertices.IsValidIndex(I)) { Valid=false; break; } if(!Valid) continue;
  if(!Surfaces.Contains(Key)) {
   if(Surfaces.Num()>=96) continue;
   auto* C=NewObject<UProceduralMeshComponent>(this); AddInstanceComponent(C); C->SetupAttachment(RootComponent); C->RegisterComponent();
   C->SetVisibility(false); C->SetCollisionEnabled(ECollisionEnabled::QueryOnly); C->SetCollisionResponseToAllChannels(ECR_Ignore); C->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block); C->bUseAsyncCooking=true;
   Surfaces.Add(Key,C);
  }
  auto* C=Surfaces[Key];
  if(P.Semantic==ESemanticLabelPICO::Floor) C->ComponentTags.AddUnique(TEXT("ChristmasFloor"));
  else C->ComponentTags.Remove(TEXT("ChristmasFloor"));
  C->SetWorldTransform(P.PlanePose);
  C->CreateMeshSection_LinearColor(0,P.Vertices,P.Indices,TArray<FVector>(),TArray<FVector2D>(),TArray<FLinearColor>(),TArray<FProcMeshTangent>(),true);
  Planes.Add(Key,P); ++DecorRevision;
  for(auto* Patch:SnowPatches) if(Patch->Support.Get()==C) Patch->NeedsResample=true;
 }
 RebuildSnowRegion();
 if(bGroundSnowHidden) HideGroundSnow();
 ScanStatus=TEXT("SCANNING - LOOK AT AN OPEN AREA OF FLOOR");
}
void AChristmasRoom::RebuildSnowRegion() {
 SnowRegion.Reset(); SnowArea=0;
 for(const auto& Pair:Planes) {
  const auto& P=Pair.Value; if(P.PlaneOrientation!=EPlaneOrientationPICO::HorizontalUpward) continue;
  for(int I=0;I+2<P.Indices.Num();I+=3) {
   FVector A=P.PlanePose.TransformPosition(P.Vertices[P.Indices[I]]),B=P.PlanePose.TransformPosition(P.Vertices[P.Indices[I+1]]),C=P.PlanePose.TransformPosition(P.Vertices[P.Indices[I+2]]);
   float Area=FMath::Abs((B.X-A.X)*(C.Y-A.Y)-(B.Y-A.Y)*(C.X-A.X))*.5f;
   if(Area<1) continue; SnowArea+=Area; SnowRegion.Add({A,B,C,SnowArea});
  }
 }
}
int AChristmasRoom::SnowCoverage(FVector P,float& Lowest) const {
 int Count=0; Lowest=TNumericLimits<float>::Max();
 for(const auto& T:SnowRegion) {
  double Den=(T.B.Y-T.C.Y)*(T.A.X-T.C.X)+(T.C.X-T.B.X)*(T.A.Y-T.C.Y);
  if(FMath::Abs(Den)<.01) continue;
  double U=((T.B.Y-T.C.Y)*(P.X-T.C.X)+(T.C.X-T.B.X)*(P.Y-T.C.Y))/Den;
  double V=((T.C.Y-T.A.Y)*(P.X-T.C.X)+(T.A.X-T.C.X)*(P.Y-T.C.Y))/Den;
  if(U>=0 && V>=0 && U+V<=1) { ++Count; Lowest=FMath::Min(Lowest,float(U*T.A.Z+V*T.B.Z+(1-U-V)*T.C.Z)); }
 }
 return Count;
}
FVector AChristmasRoom::SpawnSnow(float& FloorHeight) const {
 FVector Floor=SnowCenter;
 if(SnowRegion.Num()) {
  for(int Attempt=0;Attempt<32;++Attempt) {
  float Choice=FMath::FRand()*SnowArea;
  const FSnowTriangle* Pick=&SnowRegion.Last(); for(const auto& T:SnowRegion) if(Choice<=T.CumulativeArea) { Pick=&T; break; }
  float A,B,C; ChristmasSnowMath::TriangleWeights(FMath::FRand(),FMath::FRand(),A,B,C);
  Floor=Pick->A*A+Pick->B*B+Pick->C*C;
  float Lowest; int Overlap=SnowCoverage(Floor,Lowest);
  if(FMath::FRand()*FMath::Max(1,Overlap)<=1) { Floor.Z=Lowest; break; }
  }
 } else if(bDesktop) Floor=FVector(FMath::FRandRange(-460.f,460.f),FMath::FRandRange(-460.f,460.f),0);
 else {
  // No triangles yet: sample a disk instead of emitting a column at the anchor.
  const float Angle=FMath::FRand()*2*PI, Radius=320.f*FMath::Sqrt(FMath::FRand());
  Floor+=FVector(Radius*FMath::Cos(Angle),Radius*FMath::Sin(Angle),0);
 }
 FloorHeight=Floor.Z; float CeilingZ=SnowCenter.Z+285;
 // Query only ceilings, not a tabletop or the tree, when choosing the spawn height.
 for(const auto& Pair:Planes) {
  const auto& P=Pair.Value; if(P.PlaneOrientation!=EPlaneOrientationPICO::HorizontalDownward) continue;
  auto* const* Surface=Surfaces.Find(Pair.Key); if(!Surface) continue;
  FHitResult Hit; FCollisionQueryParams Q(SCENE_QUERY_STAT(SnowCeiling),true);
  if((*Surface)->LineTraceComponent(Hit,Floor+FVector(0,0,320),Floor+FVector(0,0,170),Q)) CeilingZ=FMath::Min(CeilingZ,float(Hit.ImpactPoint.Z-8));
 }
 return FVector(Floor.X,Floor.Y,CeilingZ-FMath::FRandRange(0.f,20.f));
}
bool AChristmasRoom::TracePlane(FVector Start,FVector End,FHitResult& Hit,UPrimitiveComponent* Only) const {
 if(Start.Z<=End.Z) return false;
 bool Found=false; float Best=1.01f;
 for(const auto& Pair:Planes) {
  auto* const* Component=Surfaces.Find(Pair.Key);
  const auto& P=Pair.Value;
  if(!Component || (Only && *Component!=Only) || P.PlaneOrientation!=EPlaneOrientationPICO::HorizontalUpward) continue;
  for(int I=0;I+2<P.Indices.Num();I+=3) {
   FVector A=P.PlanePose.TransformPosition(P.Vertices[P.Indices[I]]),B=P.PlanePose.TransformPosition(P.Vertices[P.Indices[I+1]]),C=P.PlanePose.TransformPosition(P.Vertices[P.Indices[I+2]]);
   FVector Normal=FVector::CrossProduct(B-A,C-A).GetSafeNormal(); if(Normal.Z<0) Normal=-Normal;
   if(Normal.Z<.65) continue;
   double Den=FVector::DotProduct(End-Start,Normal); if(FMath::Abs(Den)<.00001) continue;
   float T=FVector::DotProduct(A-Start,Normal)/Den; if(T<0 || T>1 || T>=Best) continue;
   FVector Point=FMath::Lerp(Start,End,T); float Z;
   if(!ChristmasSnowMath::TriangleHeight(Point.X,Point.Y,A.X,A.Y,A.Z,B.X,B.Y,B.Z,C.X,C.Y,C.Z,Z)) continue;
   Best=T; Found=true; Hit=FHitResult(const_cast<AChristmasRoom*>(this),*Component,Point,Normal); Hit.bBlockingHit=true; Hit.Distance=FVector::Dist(Start,Point); Hit.Time=T;
  }
 }
 return Found;
}
// Query triangles across all floor fragments, not the bounding rectangle of one plane.
bool AChristmasRoom::FindFloor(const FVector& Candidate,float Radius,FVector& Out) const {
 if(bDesktop) { Out=FVector(Candidate.X,Candidate.Y,0); return true; }
 FVector Center=FVector::ZeroVector;
 for(int S=0;S<9;++S) {
   FVector Q=Candidate; if(S) Q+=FVector(FMath::Cos(S*PI/4)*Radius,FMath::Sin(S*PI/4)*Radius,0);
   bool Found=false;
   for(const auto& Pair:Planes) {
    const auto& P=Pair.Value; if(P.Semantic!=ESemanticLabelPICO::Floor || P.PlaneOrientation!=EPlaneOrientationPICO::HorizontalUpward) continue;
   for(int I=0;I+2<P.Indices.Num();I+=3) {
    FVector A=P.PlanePose.TransformPosition(P.Vertices[P.Indices[I]]),B=P.PlanePose.TransformPosition(P.Vertices[P.Indices[I+1]]),C=P.PlanePose.TransformPosition(P.Vertices[P.Indices[I+2]]);
    double Den=(B.Y-C.Y)*(A.X-C.X)+(C.X-B.X)*(A.Y-C.Y); if(FMath::Abs(Den)<.01) continue;
    double U=((B.Y-C.Y)*(Q.X-C.X)+(C.X-B.X)*(Q.Y-C.Y))/Den,V=((C.Y-A.Y)*(Q.X-C.X)+(A.X-C.X)*(Q.Y-C.Y))/Den;
    if(U>=0 && V>=0 && U+V<=1) { if(!S) Center=FVector(Q.X,Q.Y,U*A.Z+V*B.Z+(1-U-V)*C.Z); Found=true; break; }
   }
   if(Found) break;
   }
   if(!Found) return false;
  }
 Out=Center; return true;
}
void AChristmasRoom::HideGroundSnow() {
 bGroundSnowHidden=true;
 for(int Index=SnowPatches.Num()-1;Index>=0;--Index) {
  auto* Patch=SnowPatches[Index];
  if(!Patch->BroadSurface) continue;
  for(auto* Other:SnowPatches) if(Other!=Patch) Other->ForgetBoundary(Patch);
  Patch->DestroyComponent();
  SnowPatches.RemoveAt(Index);
 }
}
void AChristmasRoom::Deposit(const FHitResult& Hit) {
 if(Hit.ImpactNormal.Z<.7f || !Hit.GetComponent() || Hit.GetComponent()->Bounds.BoxExtent.GetMax()<12) return;
 if(bGroundSnowHidden && Hit.GetComponent()->GetOwner()==this) return;
 if(Hit.GetActor() && Hit.GetActor()->ActorHasTag(TEXT("ChristmasUI"))) return;
 const bool Broad=Hit.GetComponent()->GetOwner()==this;
 int GroupCount=0; for(auto* P:SnowPatches) if(P->BroadSurface==Broad) ++GroupCount;
 bool Covered=false; for(auto* Patch:SnowPatches) Covered|=Patch->ContainsHit(Hit);
 if(!Covered && GroupCount<(Broad?96:48) && NewPatchesThisFrame<1) {
  ++NewPatchesThisFrame; // Failed sampling attempts consume the budget too.
  auto* Patch=NewObject<UChristmasSnow>(this); AddInstanceComponent(Patch); Patch->SetupAttachment(Hit.GetComponent()); Patch->RegisterComponent();
  if(Patch->Initialize(Hit,Broad)) { for(auto* Other:SnowPatches) Patch->SyncBoundary(Other); SnowPatches.Add(Patch); }
  else Patch->DestroyComponent();
 }
 // Tiles do not overlap. A deposit updates both sides of a shared boundary.
 for(auto* Patch:SnowPatches) Patch->AddSnow(Hit);
}
void AChristmasRoom::VerifySnow(FVector Floor) {
#if !UE_BUILD_SHIPPING
 FHitResult Hit; bool Found=TracePlane(Floor+FVector(0,0,20),Floor-FVector(0,0,20),Hit);
 int Before=0,After=0,Melted=-1;
 if(Found) {
  auto* Probe=NewObject<UChristmasSnow>(this); AddInstanceComponent(Probe); Probe->SetupAttachment(Hit.GetComponent()); Probe->RegisterComponent();
  if(Probe->Initialize(Hit,true)) {
   for(int I=0;I<8;++I) Probe->AddSnow(Hit);
   Probe->Rebuild(); if(auto* S=Probe->GetProcMeshSection(0)) Before=S->ProcIndexBuffer.Num();
   Probe->Resample(); Probe->Rebuild(); if(auto* S=Probe->GetProcMeshSection(0)) After=S->ProcIndexBuffer.Num();
   Probe->Melt(GetWorld()->TimeSeconds+50); Probe->Rebuild(); if(auto* S=Probe->GetProcMeshSection(0)) Melted=S->ProcIndexBuffer.Num(); else Melted=0;
  }
  Probe->DestroyComponent();
 }
 UE_LOG(LogTemp,Display,TEXT("Hardware snow regression plane=%d indicesBefore=%d indicesAfter=%d retained=%d"),Found,Before,After,Before>0 && Before==After);
 UE_LOG(LogTemp,Display,TEXT("Snow melt regression emptyAfter50Seconds=%d"),Before>0 && Melted==0);
#endif
}
void AChristmasRoom::Tick(float Dt) {
 Super::Tick(Dt); Poll+=Dt;
#if PLATFORM_ANDROID
 if(!bDesktop && !bRunning && !bStarting && Poll>=3) {
  Poll=0;
  if(UAndroidPermissionFunctionLibrary::CheckPermission(TEXT("com.picovr.permission.SPATIAL_DATA"))) StartScan();
 }
#endif
 if(bRunning && !bPending && Poll>=1) {
  Poll=0; bPending=true; Request=URequestSpatialPlanePICO_AsyncAction::RequestSpatialPlaneInfosPICO_Async();
  Request->OnSuccess.AddDynamic(this,&AChristmasRoom::Received); Request->OnFailure.AddDynamic(this,&AChristmasRoom::Failed); Request->Activate();
 }
 if(!bSnow) return;
 NewPatchesThisFrame=0;
 ++SnowFrame;
 for(int I=SnowPatches.Num()-1;I>=0;--I) if(!SnowPatches[I]->Support.IsValid() || SnowPatches[I]->Expired(GetWorld()->TimeSeconds)) {
  for(auto* Other:SnowPatches) if(Other!=SnowPatches[I]) Other->ForgetBoundary(SnowPatches[I]);
  SnowPatches[I]->DestroyComponent(); SnowPatches.RemoveAt(I);
 }
 MeltClock+=Dt; if(MeltClock>=.5f) { MeltClock=0; for(auto* Patch:SnowPatches) Patch->Melt(GetWorld()->TimeSeconds); }
 for(int I=0;I<Positions.Num();++I) {
  FVector& P=Positions[I]; FVector Next=P+FVector(FMath::Sin(GetWorld()->TimeSeconds+I)*5,3,-35-(I%9)*3)*FMath::Min(Dt,.05f);
  if(!P.IsZero()) {
  FCollisionQueryParams SnowQuery(SCENE_QUERY_STAT(FallingSnow),true);
  if(bGroundSnowHidden) SnowQuery.AddIgnoredActor(this);
  FHitResult Hit; bool Landed=GetWorld()->LineTraceSingleByChannel(Hit,P,Next,ECC_Visibility,SnowQuery);
  FHitResult PlaneHit; if(!bGroundSnowHidden && TracePlane(P,Next,PlaneHit) && (!Landed || PlaneHit.Distance<Hit.Distance)) { Hit=PlaneHit; Landed=true; }
  if(Landed) Deposit(Hit);
  bool Outside=false;
  if(!bDesktop && SnowRegion.Num()>0 && I%24==SnowFrame%24 && !P.IsZero()) { float Ground; Outside=SnowCoverage(Next,Ground)==0; }
  if(Landed || Outside || Next.Z<FlakeFloors[I]-5) {
   Next=SpawnSnow(FlakeFloors[I]);
  }
  } else {
   Next=SpawnSnow(FlakeFloors[I]);
   Next.Z=FMath::Lerp(double(FlakeFloors[I]+15),Next.Z,FMath::FRand());
  }
  P=Next; Flakes->UpdateInstanceTransform(I,FTransform(FQuat::Identity,P,FVector(.006+(I%3)*.002)),true,I==Positions.Num()-1);
 }
 int Resampled=0,Rebuilt=0;
 for(int I=0;I<SnowPatches.Num() && Resampled<1;++I) {
  SnowRefreshCursor%=SnowPatches.Num(); auto* Patch=SnowPatches[SnowRefreshCursor++];
  if(Patch->NeedsResample) { Patch->Resample(); ++Resampled; }
 }
 for(int I=0;I<SnowPatches.Num() && Rebuilt<1;++I) {
  SnowBuildCursor%=SnowPatches.Num(); auto* Patch=SnowPatches[SnowBuildCursor++];
  if(Patch->Dirty) { Patch->Rebuild(); ++Rebuilt; }
 }
 if(FMath::FloorToInt((GetWorld()->TimeSeconds-Dt)/10)!=FMath::FloorToInt(GetWorld()->TimeSeconds/10)) {
  int Triangles=0; for(auto* Patch:SnowPatches) if(auto* Section=Patch->GetProcMeshSection(0)) Triangles+=Section->ProcIndexBuffer.Num()/3;
  UE_LOG(LogTemp,Display,TEXT("Room snow area=%.1fm2 floorTriangles=%d fields=%d meshTriangles=%d flakes=%d"),SnowArea/10000, SnowRegion.Num(),SnowPatches.Num(),Triangles,Positions.Num());
 }
}
void AChristmasRoom::EndPlay(const EEndPlayReason::Type Reason) {
 if(PermissionRequest) PermissionRequest->OnPermissionsGrantedDynamicDelegate.RemoveAll(this);
 if(Launch) { Launch->OnSuccess.RemoveAll(this); Launch->OnFailure.RemoveAll(this); }
 if(Request) { Request->OnSuccess.RemoveAll(this); Request->OnFailure.RemoveAll(this); }
 if(bRunning) { EResultPICO R; UMRFunctionLibraryPICO::CloseSpatialPlaneScanningPICO(R); }
 Super::EndPlay(Reason);
}


