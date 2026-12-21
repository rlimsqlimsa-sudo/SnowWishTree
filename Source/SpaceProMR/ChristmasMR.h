#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "ChristmasRules.h"
#include "ChristmasMR.generated.h"
class UCameraComponent;
class UStaticMeshComponent;
class UTextRenderComponent;

// Runtime room layout with licensed WillowBoxArt Christmas meshes.
UCLASS()
class SPACEPROMR_API AChristmasScene : public AActor {
 GENERATED_BODY()
public:
 AChristmasScene();
 static constexpr int KitHandle=10001;
 static constexpr int WishHandle=10000;
 virtual void BeginPlay() override;
 virtual void Tick(float DeltaSeconds) override;
 int Grab(FVector Position,int Hand);
 void MoveHeld(int Item,FVector Position,bool FromRay=false);
 void Release(int Item,bool AllowSnap);


 void SetStatus(const FString& Message);
 void Illuminate();
 void PetDeer(FVector Hand);
 void BeginSnowWorld();
 bool IsPlaced() const { return bPlaced; }
 int GrabRay(FVector Origin,FVector Direction,float& Distance,int Holder=2);
 void RotateTree(float Degrees);
 bool CanTurnTree(FVector Origin,FVector Direction) const;
 FVector DragRay(int Item,FVector Origin,FVector Direction,float Distance,bool& Snap);
private:
 UPROPERTY() AActor* Kitten=nullptr;
 UPROPERTY() class USkeletalMeshComponent* KitMesh=nullptr;
 UPROPERTY() TArray<class UAnimSequence*> KitClips;
 int KitState=-1;
 bool KitPetPending=false,KitClose=false;
 float KitUntil=0;
 void SetKitClip(int Index);
 bool KitHeld=false,KitFall=false;
 float KitBorn=-10,KitTouch=-10,KitWait=0,KitVelocity=0,KitYaw=0,KitEnd=0;
 bool CallKitten(FVector Pos,float Yaw);
 void TickKitten(float Dt);
 UPROPERTY() class UMobileGaussianSplattingComponent* SnowWorld;
 float SnowWorldStarted=-1,LastSnowBlend=-1;
 float VisitStarted=-1;
 double FrameSampleStart=0, LastFrameAt=0;
 int32 SampleFrames=0;
 double WorstFrameMs=0;
 FVector LastLook=FVector::ZeroVector;
 double SampleTurn=0;
 UPROPERTY() class UProceduralMeshComponent* SnowShadows;
 UPROPERTY() UMaterialInstanceDynamic* ShadowTint;
 UPROPERTY() TArray<AActor*> FloorGifts;
 int32 ShadowCount=-1;
 void UpdateSnowShadows(float Blend);
 UPROPERTY() AActor* SkySleigh=nullptr;
 FTransform FlightFrame;
 bool FlightLaunched=false;
 int32 FeaturedProps=0;
 void BuildSkySleigh();
 void Gallop(float Seconds);
 UPROPERTY() AActor* Fawn;
 UPROPERTY() UProceduralMeshComponent* FawnMesh;
 FVector FawnHead=FVector::ZeroVector, FawnStop=FVector::ZeroVector;
 float LastPet=-100, PetLean=0, PetSide=0, LastFawnFrame=-1;
 float SideStepClock=0;
 bool CanPet=false, FawnArriving=false;
 void VisitPlayer(float Age);
 float FlightClock() const;
 UPROPERTY() TArray<class UProceduralMeshComponent*> Runners;
 UPROPERTY() class UProceduralMeshComponent* FlyingReins;
 TArray<FVector> RestDeer, RunningPose, ReinPoints, DeerNormals, PosedNormals;
 TBitArray<> DeerHead;
 float LastStride=-1;
 void UpdateSkySleigh(float Seconds);
 UPROPERTY() class UDirectionalLightComponent* SceneKeyLight;
 UPROPERTY() class UAudioComponent* ChristmasMusic;
 UPROPERTY() class USoundWave* EngineCue=nullptr;
 UPROPERTY() class USoundWave* MeowCue=nullptr;
 float LastMeow=-10;
 UPROPERTY() class AChristmasRoom* Room;
 UPROPERTY() TArray<AActor*> SceneObjects;
 UPROPERTY() TArray<UMaterialInstanceDynamic*> BulbMaterials;
 UPROPERTY() TArray<UStaticMeshComponent*> Bulbs;
 UPROPERTY() class UPointLightComponent* TreeLight;
 UPROPERTY() class UProceduralMeshComponent* LightHalos;
 TArray<FVector> GlowPositions;
 void UpdateLightHalos();
 void UpdateGuide();
 UPROPERTY() class UProceduralMeshComponent* TutorialCard;
 int GuideStage=-1;
 float WaveHintAt=-1;
 float TurnHintAt=-1;
 bool GuideWaveDone=false,GuideTurnDone=false;
 float GuideTurnAmount=0;
 UPROPERTY() UTextRenderComponent* ScanText;
 bool bPlaced=false;
 float LitAt=-1;
 FTransform Layout;
 void BuildScene();
 UPROPERTY() TArray<AActor*> Items;
 UPROPERTY() TArray<AActor*> Catalog;
 UPROPERTY() UStaticMeshComponent* TreeSurface;
 UPROPERTY() TArray<AActor*> GroundProps;
 void PopulateGroundProps();
 void DressRoom();
 uint32 LastDecorRevision=MAX_uint32;
 UPROPERTY() TMap<FString,AActor*> RoomDecor;
 float PropRetry=0;
 bool SmallSnowmanPlaced=false;
 TArray<FTransform> SnapTransforms;
 TArray<bool> SnapValid;
 TArray<int> ItemKinds;
 int TakeFromCatalog(int Kind,int Owner);
 void ReturnToCatalog(int Item);
 bool SurfaceSnap(int Item,FVector Origin,FVector Direction,FTransform& Result) const;
 bool AvailableSurface(int Item,FVector Position) const;
 void BuildCatalog();
 void SetCatalogOpen(bool Open);
 UPROPERTY() AActor* CatalogPanel;
 UPROPERTY() AActor* CatalogClose;
 UPROPERTY() AActor* CatalogIcon;
 bool CatalogOpen=true;
 bool CatalogEverOpened=false;
 float IconShownAt=0;
 UPROPERTY() UMaterialInstanceDynamic* IconGlowMaterial;
 UPROPERTY() USceneComponent* IconHand;
 UPROPERTY() class UProceduralMeshComponent* IconIntro;
 void UpdateCatalogInvitation();
 UPROPERTY() TArray<AActor*> Boxes;

 struct FDrop {
  FVector From,Floor;
  float Start,Duration,Yaw;
  bool Settled=false, Opened=false;
 };
 TArray<FDrop> Drops;
 UPROPERTY() AActor* Prize=nullptr;
 UPROPERTY() UProceduralMeshComponent* WishCard=nullptr;

 UPROPERTY() UTextRenderComponent* VoiceLabel=nullptr;
 int VoiceStage=0;
 float VoiceNotice=-1;
 TArray<uint8> VoiceBytes;
 int OpenedGift=-1, SelectedGift=-1, WishMessage=-1;
 float WishStart=-1, RevealTime=-1;
 FVector WishPoint=FVector::ZeroVector, RevealPoint=FVector::ZeroVector;
 UPROPERTY() TArray<AActor*> Prizes;
 UPROPERTY() AActor* HeldPrize=nullptr;
 TArray<int32> RemainingGifts;
 struct FPrizeEffect {
  float Born, Radius, Closing=-1;
  FVector Anchor;
  bool Moved=false;
  bool Car=false;
  float MotorAt=-1;
  float Heading=0;
 };
 TArray<FPrizeEffect> PrizeEffects;
 bool PrizeFXActive=false;
 void UpdatePrizes();
 void TickGifts(float Flight);
 int TakeGift(int Index);
 void ShowWish(int Stage);
 void DropGift();
 UPROPERTY() UTextRenderComponent* Status;
 TArray<int> Owners,Attached,Occupants;
 TArray<FVector> Homes,Sockets;
 static constexpr float TreeDistanceCm=108.f;
 FVector Tree=FVector(TreeDistanceCm,0,0);
 FVector FinishPosition=FVector(155,95,65);
 float Time=0;
 UStaticMeshComponent* Shape(AActor* Actor,const TCHAR* Mesh,FVector Location,FVector Scale,FLinearColor Color);
 AActor* NewObjectAt(FVector Position);
 void MakeDecoration(AActor* Actor,int Kind);
 UStaticMeshComponent* Art(AActor* Actor,const TCHAR* Name,float Size,bool Center=false);

};

UCLASS()
class SPACEPROMR_API AChristmasPawn : public APawn {
 GENERATED_BODY()
public:
 AChristmasPawn();
 virtual void BeginPlay() override;
 virtual void Tick(float DeltaSeconds) override;
 virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
private:
 UPROPERTY() UStaticMeshComponent* PointerDot;
 UPROPERTY() class UInputAction* PointerAction;
 UPROPERTY() class UInputAction* LightPreviewAction;
 void PreviewLights();
 bool TriggerDown=false,PointerDown=false;
 float LastEmptyTrigger=-10;
 int PointerItem=-1,PointerSource=-1;
 float PointerDistance=100;
 void TriggerPressed();
 void TriggerReleased();
 void UpdatePointer();
 UPROPERTY() UCameraComponent* Camera;
 UPROPERTY() AChristmasScene* Scene;
 UPROPERTY() TArray<class UHandTrackingComponentPICO*> TrackedHands;
 void AimBeam(int H,FVector Start,FVector End,bool Active);
 UPROPERTY() TArray<UStaticMeshComponent*> HandBeams;
 bool HandRay[2]={false,false};
 float HandDistance[2]={100,100};
 bool Pinching[2]={false,false};
 int Held[2]={-1,-1};
 bool bXR=false;
 float Reach=100;
 float BlendRetry=0;
 ChristmasRules::ClapGesture Clap;
 ChristmasRules::WaveGesture RightWave;
 FVector LastPalmOffset=FVector::ZeroVector;
 float WaveTravel=0;
 bool WaveTracking=false;
 ChristmasRules::TreeTurnGesture LeftTurn;
 FVector LeftTurnAxis=FVector::RightVector;
 void UpdateHand(int Hand,bool Valid,FVector Thumb,FVector Index);
};

UCLASS()
class SPACEPROMR_API AChristmasGameMode : public AGameModeBase {
 GENERATED_BODY()
public: AChristmasGameMode();
};








