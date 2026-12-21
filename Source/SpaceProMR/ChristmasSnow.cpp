#include "ChristmasSnow.h"
#include "ChristmasSnowMath.h"
#include "ChristmasRoom.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"

bool UChristmasSnow::Initialize(const FHitResult& Hit,bool Broad) {
 Support=Hit.GetComponent(); if(!Support.IsValid()) return false;
 Seed=int(GetTypeHash(Hit.ImpactPoint)%997);
 BroadSurface=Broad;
 Step=Broad?7.5f:1.f; Radius=Broad?15.f:4.2f; Cap=Broad?2.5f:1.2f;
 const float Tile=(N-1)*Step;
 FVector Origin(FMath::RoundToFloat(Hit.ImpactPoint.X/Tile)*Tile,FMath::RoundToFloat(Hit.ImpactPoint.Y/Tile)*Tile,Hit.ImpactPoint.Z);
 SetWorldLocationAndRotation(Origin,FQuat::Identity);
 SetWorldScale3D(FVector::OneVector);
 SetCollisionEnabled(ECollisionEnabled::NoCollision); SetCastShadow(false);
 SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Christmas/WillowBoxArt/M_Snow.M_Snow")));
 Density.Init(0,N*N); BaseZ.Init(0,N*N); Valid.Init(0,N*N);
 Deposits.Init(0,Layers*N*N); for(float& T:LayerTimes) T=-1000;
 LastDeposit=GetWorld()->TimeSeconds;
 Resample();
 int Count=0; for(uint8 V:Valid) Count+=V!=0;
 return Count>4 && ContainsHit(Hit);
}
void UChristmasSnow::Resample() {
 NeedsResample=false; if(!Support.IsValid()) return;
 FCollisionQueryParams Query(SCENE_QUERY_STAT(SnowSupport),true);
 const FTransform Frame=GetComponentTransform();
 auto* Room=Cast<AChristmasRoom>(Support->GetOwner());
 for(int Y=0;Y<N;++Y) for(int X=0;X<N;++X) {
  int I=Y*N+X;
  FVector P=Frame.TransformPosition(FVector((X-N/2)*Step,(Y-N/2)*Step,BaseZ[I])); FHitResult Surface;
  // Detailed mesh trace avoids snow resting on the tree's convex collision hull.
  bool Hit=Room && BroadSurface?Room->TracePlane(P+FVector(0,0,20),P-FVector(0,0,20),Surface,Support.Get()):Support->LineTraceComponent(Surface,P+FVector(0,0,7),P-FVector(0,0,7),Query);
  if(!Hit && BroadSurface && Cast<UStaticMeshComponent>(Support.Get())) Hit=Support->LineTraceComponent(Surface,P+FVector(0,0,20),P-FVector(0,0,20),Query);
  Valid[I]=Hit && Surface.ImpactNormal.Z>.65f;
  if(Valid[I]) BaseZ[I]=Frame.InverseTransformPosition(Surface.ImpactPoint).Z;
  else { Density[I]=0; for(int L=0;L<Layers;++L) Deposits[L*N*N+I]=0; }
 }
 Dirty=true;
}
bool UChristmasSnow::ContainsHit(const FHitResult& Hit) const {
 if(Hit.GetComponent()!=Support.Get()) return false;
 const FVector P=GetComponentTransform().InverseTransformPosition(Hit.ImpactPoint);
 const float Limit=N/2*Step;
 if(FMath::Abs(P.X)>Limit || FMath::Abs(P.Y)>Limit) return false;
 const int CX=FMath::Clamp(FMath::RoundToInt(P.X/Step)+N/2,0,N-1),CY=FMath::Clamp(FMath::RoundToInt(P.Y/Step)+N/2,0,N-1);
 return Valid[CY*N+CX] && FMath::Abs(P.Z-BaseZ[CY*N+CX])<=3;
}
bool UChristmasSnow::AddSnow(const FHitResult& Hit) {
 if(Hit.GetComponent()!=Support.Get()) return false;
 const FVector P=GetComponentTransform().InverseTransformPosition(Hit.ImpactPoint);
 if(FMath::Abs(P.X)>N/2*Step+Radius || FMath::Abs(P.Y)>N/2*Step+Radius || FMath::Abs(P.Z)>10) return false;
 const float DepositSeed=float(GetTypeHash(Hit.ImpactPoint)%997);
 const float Now=GetWorld()->TimeSeconds;
 const int Epoch=FMath::FloorToInt(Now/5.f),Layer=Epoch%Layers;
 if(LayerTimes[Layer]!=Epoch*5.f) {
  LayerTimes[Layer]=Epoch*5.f; for(int I=0;I<N*N;++I) Deposits[Layer*N*N+I]=0;
 }
 bool Changed=false;
 for(int Y=0;Y<N;++Y) for(int X=0;X<N;++X) {
  const int I=Y*N+X; if(!Valid[I] || FMath::Abs(BaseZ[I]-P.Z)>7) continue;
  const float U=((X-N/2)*Step-P.X)/Radius,V=((Y-N/2)*Step-P.Y)/Radius;
  float Amount=ChristmasSnowMath::Deposit(U,V,DepositSeed)*(BroadSurface?.32f:.36f);
  if(Amount>.001f) { Deposits[Layer*N*N+I]=FMath::Min(3.f,Deposits[Layer*N*N+I]+Amount); Density[I]=DensityAt(I,Now); Changed=true; }
 }
 if(Changed) LastDeposit=Now;
 Dirty|=Changed; return Changed;
}
float UChristmasSnow::DensityAt(int Index,float Now) const {
 float Sum=0; for(int L=0;L<Layers;++L) Sum+=Deposits[L*N*N+Index]*ChristmasSnowMath::SnowLife(Now-LayerTimes[L]);
 return FMath::Min(3.f,Sum);
}
void UChristmasSnow::Melt(float Now) {
 for(int I=0;I<Density.Num();++I) {
  float Next=Valid[I]?DensityAt(I,Now):0;
  if(FMath::Abs(Next-Density[I])>.0001f) { Density[I]=Next; Dirty=true; }
 }
}
void UChristmasSnow::ForgetBoundary(const UChristmasSnow* Other) {
 if(Other->Support!=Support || Other->Step!=Step) return;
 FVector P=GetComponentTransform().InverseTransformPosition(Other->GetComponentLocation());
 float Tile=(N-1)*Step;
 if(FMath::Abs(P.Z)>1) return;
 if(FMath::Abs(P.Y)<.1f && FMath::Abs(FMath::Abs(P.X)-Tile)<.1f) Neighbors&=~(P.X<0?1:2);
 if(FMath::Abs(P.X)<.1f && FMath::Abs(FMath::Abs(P.Y)-Tile)<.1f) Neighbors&=~(P.Y<0?4:8);
 Dirty=true;
}
void UChristmasSnow::SyncBoundary(UChristmasSnow* Other) {
 if(Other==this || Other->Support!=Support || Other->Step!=Step) return;
 for(int Y=0;Y<N;++Y) for(int X=0;X<N;++X) if(X==0 || Y==0 || X==N-1 || Y==N-1) {
  int I=Y*N+X; if(!Valid[I]) continue;
  FVector W=GetComponentTransform().TransformPosition(FVector((X-N/2)*Step,(Y-N/2)*Step,BaseZ[I]));
  FVector P=Other->GetComponentTransform().InverseTransformPosition(W);
  int OX=FMath::RoundToInt(P.X/Step)+N/2,OY=FMath::RoundToInt(P.Y/Step)+N/2;
  if(OX<0 || OX>=N || OY<0 || OY>=N) continue;
  int J=OY*N+OX;
  if(Other->Valid[J] && FMath::Abs(P.Z-Other->BaseZ[J])<.5f && FMath::Abs(P.X-(OX-N/2)*Step)<.01f && FMath::Abs(P.Y-(OY-N/2)*Step)<.01f) {
   if(X==0 && OX==N-1) { Neighbors|=1; Other->Neighbors|=2; }
   if(X==N-1 && OX==0) { Neighbors|=2; Other->Neighbors|=1; }
   if(Y==0 && OY==N-1) { Neighbors|=4; Other->Neighbors|=8; }
   if(Y==N-1 && OY==0) { Neighbors|=8; Other->Neighbors|=4; }
   // Copy aged deposits too: joining a tile must not rejuvenate old snow.
   for(int L=0;L<Layers;++L) {
    float T=FMath::Max(LayerTimes[L],Other->LayerTimes[L]);
    if(LayerTimes[L]!=T) { for(int K=0;K<N*N;++K) Deposits[L*N*N+K]=0; LayerTimes[L]=T; }
    if(Other->LayerTimes[L]!=T) { for(int K=0;K<N*N;++K) Other->Deposits[L*N*N+K]=0; Other->LayerTimes[L]=T; }
    Deposits[L*N*N+I]=Other->Deposits[L*N*N+J]=FMath::Max(Deposits[L*N*N+I],Other->Deposits[L*N*N+J]);
   }
   Density[I]=Other->Density[J]=DensityAt(I,GetWorld()->TimeSeconds); Dirty=Other->Dirty=true;
  }
 }
}
float UChristmasSnow::HeightAt(int X,int Y) const {
 X=FMath::Clamp(X,0,N-1); Y=FMath::Clamp(Y,0,N-1);
 const int I=Y*N+X; return BaseZ[I]+ChristmasSnowMath::Height(Density[I],Cap);
}
void UChristmasSnow::Rebuild() {
 Dirty=false;
 struct FSample { FVector P,N; float D; };
 TArray<FVector> V,Normals; TArray<int32> Indices; TArray<FVector2D> UV;
 auto Sample=[&](int X,int Y) {
  const int I=Y*N+X;
  FVector W=GetComponentTransform().TransformPosition(FVector((X-N/2)*Step,(Y-N/2)*Step,0));
  float Noise=FMath::Sin(W.X*.17f+W.Y*.09f)*FMath::Cos(W.Y*.13f),Fade=1;
  if(!(Neighbors&1)) Fade*=ChristmasSnowMath::EdgeFade(X*Step,Noise);
  if(!(Neighbors&2)) Fade*=ChristmasSnowMath::EdgeFade((N-1-X)*Step,Noise);
  if(!(Neighbors&4)) Fade*=ChristmasSnowMath::EdgeFade(Y*Step,Noise);
  if(!(Neighbors&8)) Fade*=ChristmasSnowMath::EdgeFade((N-1-Y)*Step,Noise);
  FVector Normal(-(HeightAt(X+1,Y)-HeightAt(X-1,Y))/(2*Step),-(HeightAt(X,Y+1)-HeightAt(X,Y-1))/(2*Step),1);
  return FSample{FVector((X-N/2)*Step,(Y-N/2)*Step,BaseZ[I]+ChristmasSnowMath::Height(Density[I]*Fade,Cap)+.08f),Normal.GetSafeNormal(),Density[I]*Fade};
 };
 auto Triangle=[&](FSample A,FSample B,FSample C) {
  // Clip each triangle against the snow contour instead of exposing square tiles.
  TArray<FSample,TInlineAllocator<4>> Poly; FSample Input[]={A,B,C};
  constexpr float Edge=.045f;
  for(int I=0;I<3;++I) {
   const auto& P=Input[I]; const auto& Q=Input[(I+1)%3]; bool In=P.D>Edge,Next=Q.D>Edge;
   if(In) Poly.Add(P);
   if(In!=Next) { float T=(Edge-P.D)/(Q.D-P.D); Poly.Add({FMath::Lerp(P.P,Q.P,T),FMath::Lerp(P.N,Q.N,T).GetSafeNormal(),Edge}); }
  }
  if(Poly.Num()<3) return;
  int Start=V.Num(); for(const auto& P:Poly) { V.Add(P.P); Normals.Add(P.N); UV.Add(FVector2D(P.P.X*.04,P.P.Y*.04)); }
  // Unreal's visible +Z grid uses clockwise winding, as in CreateGridMeshWelded.
  for(int I=1;I+1<Poly.Num();++I) { Indices.Add(Start); Indices.Add(Start+I+1); Indices.Add(Start+I); }
 };
 for(int Y=0;Y<N-1;++Y) for(int X=0;X<N-1;++X) {
  int A=Y*N+X,B=A+1,C=A+N,D=C+1;
  // Never bridge gaps or a steep step between separate branches/surface levels.
  auto Safe=[&](int I,int J,int K) { return Valid[I]&&Valid[J]&&Valid[K] && FMath::Max3(BaseZ[I],BaseZ[J],BaseZ[K])-FMath::Min3(BaseZ[I],BaseZ[J],BaseZ[K])<Step*1.8f; };
  if(Safe(A,B,D)) Triangle(Sample(X,Y),Sample(X+1,Y),Sample(X+1,Y+1));
  if(Safe(A,D,C)) Triangle(Sample(X,Y),Sample(X+1,Y+1),Sample(X,Y+1));
 }
 CreateMeshSection_LinearColor(0,V,Indices,Normals,UV,TArray<FLinearColor>(),TArray<FProcMeshTangent>(),false);
}
