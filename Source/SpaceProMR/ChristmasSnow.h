#pragma once
#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "ChristmasSnow.generated.h"

// A bounded, surface-conforming snow field. Deposits share vertices and merge.
UCLASS()
class SPACEPROMR_API UChristmasSnow : public UProceduralMeshComponent {
 GENERATED_BODY()
public:
 bool Initialize(const FHitResult& Hit,bool Broad);
 bool AddSnow(const FHitResult& Hit);
 bool ContainsHit(const FHitResult& Hit) const;
 void SyncBoundary(UChristmasSnow* Other);
 void Rebuild();
 void Melt(float Now);
 bool Expired(float Now) const { return Now-LastDeposit>50; }
 void ForgetBoundary(const UChristmasSnow* Other);
 bool Dirty=false;
 bool NeedsResample=false;
 void Resample();
 bool BroadSurface=false;
 TWeakObjectPtr<UPrimitiveComponent> Support;
private:
 static constexpr int N=17;
 static constexpr int Layers=10;
 TArray<float> Deposits;
 float LayerTimes[Layers];
 float LastDeposit=0;
 float DensityAt(int Index,float Now) const;
 float Step=1,Radius=4,Cap=3;
 int Seed=0;
 TArray<float> Density,BaseZ;
 TArray<uint8> Valid;
 uint8 Neighbors=0;
 float HeightAt(int X,int Y) const;
};
