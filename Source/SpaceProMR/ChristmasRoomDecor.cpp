#include "ChristmasMR.h"
#include "ChristmasRoom.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace {
using Label=ESemanticLabelPICO;
using Orient=EPlaneOrientationPICO;
struct DecorSurface {
 FVector Origin,Across,Up,Out;
 FBox2D Bounds{ForceInit};
 TArray<FVector2D> Points;
 const FSpatialPlaneInfoPICO& Plane;
 explicit DecorSurface(const FSpatialPlaneInfoPICO& P):Plane(P){}
 bool Project(FVector Viewer,bool Vertical) {
  if(Plane.Vertices.Num()<3) return false;
  Origin=Plane.PlanePose.TransformPosition(Plane.Vertices[0]);
  Out=FVector::ZeroVector;
  for(int I=0;I+2<Plane.Indices.Num();I+=3) {
   auto At=[&](int J){return Plane.PlanePose.TransformPosition(Plane.Vertices[Plane.Indices[I+J]]);};
   Out=FVector::CrossProduct(At(1)-At(0),At(2)-At(0)).GetSafeNormal();
   if(!Out.IsNearlyZero()) break;
  }
  if(Out.IsNearlyZero() || (Vertical?FMath::Abs(Out.Z)>.12:FMath::Abs(Out.Z)<.99)) return false;
  if(Vertical) {
   if(FVector::DotProduct(Viewer-Origin,Out)<0) Out=-Out;
   Across=FVector::CrossProduct(Out,FVector::UpVector).GetSafeNormal();
   Up=FVector::CrossProduct(Across,Out);
  } else {
   Across=Plane.PlanePose.TransformVectorNoScale(Plane.Vertices[Plane.Indices[1]]-Plane.Vertices[Plane.Indices[0]]).GetSafeNormal2D();
   if(Across.IsNearlyZero()) return false;
   Up=FVector::CrossProduct(FVector::UpVector,Across);
  }
  for(auto V:Plane.Vertices) {
   FVector D=Plane.PlanePose.TransformPosition(V)-Origin;
   FVector2D Q(D|Across,D|Up);
   Bounds+=Q; Points.Add(Q);
  }
  return true;
 }
 bool Supports(FVector2D Q) const {
  for(int I=0;I+2<Plane.Indices.Num();I+=3) {
   const auto A=Points[Plane.Indices[I]],B=Points[Plane.Indices[I+1]],C=Points[Plane.Indices[I+2]];
   const double Den=(B-A)^(C-A);
   if(FMath::Abs(Den)<.001) continue;
   const double U=((Q-A)^(C-A))/Den,V=((B-A)^(Q-A))/Den;
   if(U>=-.0001 && V>=-.0001 && U+V<=1.0001) return true;
  }
  return false;
 }
};
}

void AChristmasScene::DressRoom() {
 if(SnowWorldStarted>=0 || !Room || LastDecorRevision==Room->DecorRevision) return;
 LastDecorRevision=Room->DecorRevision;
 const FVector Viewer=Layout.GetLocation();
 const auto* Planes=&Room->DecorPlanes();
#if !UE_BUILD_SHIPPING
 TMap<FString,FSpatialPlaneInfoPICO> Fixtures;
 if(FParse::Param(FCommandLine::Get(),TEXT("FestiveRoomTest"))) {
  auto Quad=[&](FString Key,Label L,Orient O,FVector Center,FVector X,FVector Y){
   auto& P=Fixtures.Add(Key); P.Semantic=L; P.PlaneOrientation=O; P.PlanePose=FTransform::Identity;
   P.Vertices={Viewer+Center-X-Y,Viewer+Center+X-Y,Viewer+Center+X+Y,Viewer+Center-X+Y};
   P.Indices={0,1,2,0,2,3};
  };
  Quad(TEXT("A"),Label::Wall,Orient::Vertical,{320,0,145},{0,220,0},{0,0,145});
  Quad(TEXT("B"),Label::Door,Orient::Vertical,{320,0,105},{0,52,0},{0,0,105});
  Quad(TEXT("C"),Label::Window,Orient::Vertical,{0,265,155},{80,0,0},{0,0,68});
  Quad(TEXT("D"),Label::Table,Orient::HorizontalUpward,{230,-120,80},{65,0,0},{0,50,0});
  Quad(TEXT("E"),Label::Ceiling,Orient::HorizontalDownward,{0,0,290},{300,0,0},{0,280,0});
  Quad(TEXT("F"),Label::Table,Orient::HorizontalUpward,{0,20,80},{80,0,0},{0,50,0});
  Planes=&Fixtures;
 }
#endif
 TArray<FBox> Blocked;
 TArray<FString> Keys;
 Planes->GetKeys(Keys); Keys.Sort();
 for(const auto& Pair:*Planes) {
  const auto& P=Pair.Value;
  if(P.Semantic!=Label::Door && P.Semantic!=Label::Opening && P.Semantic!=Label::Window &&
     P.Semantic!=Label::Screen && P.Semantic!=Label::Wall_Art) continue;
  FBox B(ForceInit);
  for(auto V:P.Vertices) B+=P.PlanePose.TransformPosition(V);
  if(B.IsValid) Blocked.Add(B.ExpandBy(10));
 }
 TSet<FString> Keep;
 TArray<FVector> Used;
 int Walls=0,Lights=0,Tables=0,Windows=0;
 for(const FString& Id:Keys) {
  const auto& P=Planes->FindChecked(Id);
  const bool Wall=P.Semantic==Label::Wall && P.PlaneOrientation==Orient::Vertical;
  const bool Window=P.Semantic==Label::Window && P.PlaneOrientation==Orient::Vertical;
  const bool Ceiling=P.Semantic==Label::Ceiling && P.PlaneOrientation==Orient::HorizontalDownward;
  const bool Table=(P.Semantic==Label::Table || P.Semantic==Label::Cabinet) && P.PlaneOrientation==Orient::HorizontalUpward;
  if(!Wall && !Window && !Ceiling && !Table) continue;
  DecorSurface S(P);
  if(!S.Project(Viewer,Wall||Window)) continue;
  auto Place=[&](FString Kind,double W,double H,double Height,int& Count,int Max){
   if(Count>=Max || S.Bounds.GetSize().X<2*W || S.Bounds.GetSize().Y<2*H) return;
   const bool Strand=Kind==TEXT("Lights");
   const FString Key=Kind+TEXT("_")+Id;
   const FVector2D Mid=S.Bounds.GetCenter(), RoomSize=S.Bounds.GetSize()*.5-FVector2D(W,H);
   for(FVector2D Offset:{FVector2D(0,0),FVector2D(-.83,0),FVector2D(.83,0),FVector2D(0,.83),FVector2D(0,-.83),FVector2D(.8,.8),FVector2D(-.8,-.8)}) {
    FVector2D Q=Mid+Offset*RoomSize;
    if(Wall) Q.Y=FMath::Clamp((Viewer.Z+Height-S.Origin.Z)/S.Up.Z,S.Bounds.Min.Y+H,S.Bounds.Max.Y-H);
    if(Window) Q.Y=S.Bounds.Max.Y-H-1;
    if(Ceiling && Offset.IsNearlyZero()) continue;
    FVector At=S.Origin+Q.X*S.Across+Q.Y*S.Up;
    const double Z=At.Z-Viewer.Z;
    if(FVector::Dist2D(At,Viewer)<125 || FVector::Dist2D(At,Tree)<90 || FVector::Dist2D(At,Viewer)>620) continue;
    if((Table && (Z<45 || Z>130)) || (Ceiling && (Z<238 || Z>395)) ||
       (Window && Z<140) || (Wall && (Strand?Z<215:Z<130 || Z>195))) continue;
    if(Used.ContainsByPredicate([&](FVector V){return FVector::Dist(V,At)<(Strand?90:68);})) continue;
    if(Table && GroundProps.ContainsByPredicate([&](AActor* A){return FVector::Dist2D(A->GetActorLocation(),At)<50;})) continue;
    bool Fits=true;
    for(int X=-4;X<=4 && Fits;++X) for(int Y=-2;Y<=2;++Y)
     if(!S.Supports(Q+FVector2D(W*X/4,H*Y/2))) { Fits=false; break; }
    if(!Fits) continue;
    FRotator Face=(At-Viewer).GetSafeNormal2D().Rotation();
    if(Wall || Window) {
     At+=S.Out*(Strand?5.:9.);
     Face=(-S.Out.GetSafeNormal2D()).Rotation();
     FBox Footprint(At-S.Across.GetAbs()*W-FVector(0,0,H),At+S.Across.GetAbs()*W+FVector(0,0,H));
     if(Wall && Blocked.ContainsByPredicate([&](const FBox& B){return B.Intersect(Footprint);})) continue;
    } else if(Ceiling) {
     Face=FVector::CrossProduct(S.Across,FVector::UpVector).Rotation();
     At.Z-=3;
    }
    ++Count; Keep.Add(Key); Used.Add(At);
    if(auto* Existing=RoomDecor.FindRef(Key)) {
     if(FVector::Dist(Existing->GetActorLocation(),At)>4 || !Existing->GetActorRotation().Equals(Face,5))
      Existing->SetActorLocationAndRotation(At,Face);
     return;
    }
    AActor* A=NewObjectAt(At); RoomDecor.Add(Key,A);
    A->SetActorRotation(Face); A->SetActorEnableCollision(false);
    auto Part=[&](const TCHAR* Name,float Size,FVector Pos,bool Center=true) {
     auto* C=Art(A,Name,Size,Center);
     if(C) { C->SetRelativeLocation(C->GetRelativeLocation()+Pos);
      C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetCastShadow(false); }
     return C;
    };
    if(Table) {
     Part(TEXT("WBA_Environment_ChristmasTree"),30,{0,-6,0},false);
     Part(TEXT("WBA_Prop_GiftBox_02"),10,{-6,9,0},false);
     Part(TEXT("WBA_Prop_GiftBox_04"),7,{-10,1,0},false);
    } else if(!Strand) {
     Part(TEXT("RodinWreath"),53,FVector::ZeroVector);
    } else {
     const double Span=Window?74.:148.;
     const double Top=Ceiling?0.:10.;
     Part(TEXT("WBA_Decoration_LightString"),Span,{0,0,Top-10});
     TArray<FVector> V; TArray<int32> Tri; TArray<FVector2D> UV; TArray<FLinearColor> Colors;
     for(int J=-1;J<=1;++J) {
      double Y=Span*.36*J,Len=J==0?34.:23.;
      auto* Thread=Shape(A,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"),FVector(-1,Y,Top-Len*.5),FVector(.003,.003,Len/100),FLinearColor(.75f,.42f,.09f));
      Thread->SetCollisionEnabled(ECollisionEnabled::NoCollision);
      const FVector Star(-1,Y,Top-Len);
      auto* C=Part(TEXT("WBA_Decoration_StarTopper"),J==0?14.f:10.f,Star);
      if(C) {
       auto* Glow=UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Christmas/WillowBoxArt/M_ChristmasGlow.M_ChristmasGlow")),C);
       if(Glow) { Glow->SetScalarParameterValue(TEXT("Glow"),1.5f); C->SetMaterial(0,Glow); }
      }
      const int Base=V.Num(); const double R=J==0?19:13;
      for(FVector2D U:{FVector2D(0,0),FVector2D(1,0),FVector2D(1,1),FVector2D(0,1)}) {
       V.Add(Star+FVector(-3,(U.X*2-1)*R,(U.Y*2-1)*R)); UV.Add(U); Colors.Add(FLinearColor(1,.54f,.11f,.55f));
      }
      for(int K:{0,1,2,0,2,3}) Tri.Add(Base+K);
     }
     auto* Halo=NewObject<UProceduralMeshComponent>(A); A->AddInstanceComponent(Halo);
     Halo->SetupAttachment(A->GetRootComponent()); Halo->SetCollisionEnabled(ECollisionEnabled::NoCollision);
     Halo->SetCastShadow(false); Halo->RegisterComponent();
     Halo->CreateMeshSection_LinearColor(0,V,Tri,{},UV,Colors,{},false);
     Halo->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Christmas/WillowBoxArt/M_LightHalo.M_LightHalo")));
    }
    UE_LOG(LogTemp,Display,TEXT("Festive room placed %s at %s"),*Key,*At.ToString());
    return;
   }
  };
  if(Wall) { Place(TEXT("Wreath"),32,32,162,Walls,3); Place(TEXT("Lights"),80,33,243,Lights,3); }
  if(Ceiling) Place(TEXT("Lights"),80,8,0,Lights,3);
  if(Window) Place(TEXT("Lights"),41,33,0,Windows,2);
  if(Table) Place(TEXT("Table"),20,20,0,Tables,2);
 }
 for(auto It=RoomDecor.CreateIterator();It;++It) if(!Keep.Contains(It.Key())) {
  SceneObjects.RemoveSingleSwap(It.Value()); It.Value()->Destroy(); It.RemoveCurrent();
 }
}

