#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Camera/PlayerCameraManager.h"

namespace OrangePet {
 enum Clip { Sit, Rise, Walk, Down, Pet, Stand, Count };
 static constexpr float Size=.65f;
}
bool AChristmasScene::CallKitten(FVector Pos,float Yaw) {
 if(!Kitten){
  auto* Model=LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/AnimX/Cats/Realistic/Mesh/SK_Cat_R.SK_Cat_R"));
  if(!Model)return false;
  const TCHAR* Names[]={TEXT("Rest/A_Cat_Rest_Sit_Idle"),TEXT("Rest/A_Cat_Rest_Sit_from"),TEXT("Move/A_Cat_Move_Walk_F"),TEXT("Rest/A_Cat_Rest_Sit_to"),TEXT("Action/A_Cat_Action_Pet_sit"),TEXT("Idle/A_Cat_Idle_Base")};
  static_assert(UE_ARRAY_COUNT(Names)==OrangePet::Count);
  KitClips.Reset();
  for(auto* Name:Names){
   FString Path=FString(TEXT("/Game/AnimX/_Common/CatMannequin/Anim/"))+Name;
   auto* Clip=LoadObject<UAnimSequence>(nullptr,*(Path+TEXT(".")+FPaths::GetCleanFilename(Path)));
   if(!Clip || Clip->GetSkeleton()!=Model->GetSkeleton())return false;
   KitClips.Add(Clip);
  }
  Kitten=NewObjectAt(Pos);
  KitMesh=NewObject<USkeletalMeshComponent>(Kitten);
  Kitten->AddInstanceComponent(KitMesh); KitMesh->SetupAttachment(Kitten->GetRootComponent());
  KitMesh->SetSkeletalMesh(Model);
  KitMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  KitMesh->SetCastShadow(false);
  KitMesh->SetRelativeScale3D(FVector(OrangePet::Size));
  KitMesh->SetRelativeLocationAndRotation(FVector(0,0,-14),FRotator(0,-90,0));
  KitMesh->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPose;
  KitMesh->RegisterComponent();
  KitMesh->SetForcedLOD(5);
  auto* Hit=NewObject<UBoxComponent>(Kitten);Kitten->AddInstanceComponent(Hit);Hit->SetupAttachment(Kitten->GetRootComponent());
  Hit->SetBoxExtent(FVector(16,8,14)); Hit->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
  Hit->SetCollisionResponseToAllChannels(ECR_Ignore);Hit->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);Hit->RegisterComponent();
 }
 Kitten->SetActorLocationAndRotation(Pos,FRotator(0,Yaw+180,0));
 KitEnd=0;KitBorn=Time;KitTouch=-10;KitHeld=false;KitFall=true;KitWait=Time+2;KitVelocity=0;KitYaw=Yaw+180;
 KitPetPending=false;KitState=-1;
 SetKitClip(OrangePet::Sit);
 return true;
}

void AChristmasScene::SetKitClip(int Index){
 if(KitState==Index)return;
 KitState=Index;
 KitMesh->PlayAnimation(KitClips[Index],Index==OrangePet::Sit || Index==OrangePet::Walk || Index==OrangePet::Stand);
 if(MeowCue && (Index==OrangePet::Pet || (Index==OrangePet::Sit && Time-KitBorn<.1f)) && Time-LastMeow>3.f){
  LastMeow=Time;
  UGameplayStatics::PlaySoundAtLocation(this,MeowCue,Kitten->GetActorLocation(),.56f,Index==OrangePet::Pet?1.13f:1.04f);
 }
 KitUntil=Time+KitClips[Index]->GetPlayLength();
 UE_LOG(LogTemp,Display,TEXT("OrangePet %s duration %.2f"),*KitClips[Index]->GetName(),KitUntil-Time);
}
void AChristmasScene::TickKitten(float Dt){
 if(!Kitten || Time-KitBorn<1.f)return;
 FVector P=Kitten->GetActorLocation();
 // UE forced LOD is one-based. Both levels retain the original fur cards.
 if(auto* PC=GetWorld()->GetFirstPlayerController();PC && PC->PlayerCameraManager){
  const double D=FVector::Dist(P,PC->PlayerCameraManager->GetCameraLocation());
  if(!KitClose && D<75.){ KitClose=true;KitMesh->SetForcedLOD(4); }
  else if(KitClose && D>95.){ KitClose=false;KitMesh->SetForcedLOD(5); }
 }
 const float Step=FMath::Min(.05f,Dt);
 auto Support=[&](FVector Point){
  FHitResult Hit;
  double Base=Layout.GetLocation().Z;
  if(Room && Room->TracePlane(Point+FVector(0,0,3),FVector(Point.X,Point.Y,Base-15),Hit)) Base=Hit.ImpactPoint.Z;
  return Base+14.;
 };
 bool Walk=false;
 float Cuddle=1-FMath::SmoothStep(.1f,1.25f,Time-KitTouch);
 if(!KitHeld){
  if(KitFall){
   double Height=Support(P);
   KitVelocity+=Step*420;
   P.Z=FMath::Max(Height,P.Z-KitVelocity*Step);
   if(P.Z<=Height+.01){KitFall=false;KitWait=Time+1;KitVelocity=0;}
  } else if(Time>KitWait && Cuddle<=0 && !KitPetPending){
   Walk=true;
   if(KitState==OrangePet::Walk || KitState==OrangePet::Stand){
   if(Time>KitEnd){
    KitYaw=Kitten->GetActorRotation().Yaw+FMath::FRandRange(-115.f,115.f);
    KitEnd=Time+FMath::FRandRange(2.f,3.6f);
   }
   FRotator Rot=FMath::RInterpConstantTo(Kitten->GetActorRotation(),FRotator(0,KitYaw,0),Step,105);
   Kitten->SetActorRotation(Rot);
   Walk=true;
   if(FMath::Abs(FMath::FindDeltaAngleDegrees(float(Rot.Yaw),KitYaw))<30){
    FVector Next=P+Rot.Vector()*Step*14.7;
    FVector Probe=Next+Rot.Vector()*13;
    bool Safe=FMath::Abs(Support(Probe)-P.Z)<3 && (FVector::Dist2D(Probe,Tree)>52 || FVector::Dist2D(Next,Tree)>FVector::Dist2D(P,Tree)) && (FVector::Dist2D(Probe,Layout.GetLocation())<210 || FVector::Dist2D(Probe,Layout.GetLocation())<FVector::Dist2D(P,Layout.GetLocation()));
    for(auto* A:GroundProps) if(FVector::Dist2D(Probe,A->GetActorLocation())<32 && FVector::Dist2D(Next,A->GetActorLocation())<=FVector::Dist2D(P,A->GetActorLocation())) Safe=false;
    for(auto* A:Boxes) if(!A->IsHidden() && FVector::Dist(Probe,A->GetActorLocation())<22 && FVector::Dist(Next,A->GetActorLocation())<=FVector::Dist(P,A->GetActorLocation())) Safe=false;
    FHitResult Block; FCollisionQueryParams Q;Q.AddIgnoredActor(Kitten);
    for(auto* Gift:FloorGifts){
     FVector G=Gift->GetActorLocation();
     if(FMath::Abs(G.Z-P.Z)>35)continue;
     if(FVector::Dist2D(Next,G)>FVector::Dist2D(P,G)) Q.AddIgnoredActor(Gift);
     else if(FVector::Dist2D(Probe,G)<16)Safe=false;
    }
    if(Safe && FMath::Abs(Support(Next)-P.Z)<3 && !GetWorld()->LineTraceSingleByChannel(Block,P,Probe,ECC_Visibility,Q)){
     Next.Z=Support(Next);P=Next;
    }else {KitYaw=Rot.Yaw+125;KitEnd=Time+2.8f;Walk=true;}
   }
   if(Time+Step>=KitEnd)KitWait=Time+2.4f;
   }
  }
  Kitten->SetActorLocation(P);
 }
 if(KitHeld || KitFall){
  KitPetPending=false;
  SetKitClip(OrangePet::Sit);
  return;
 }
 if(KitState==OrangePet::Down || KitState==OrangePet::Pet){
  if(Time<KitUntil)return;
  SetKitClip(OrangePet::Sit);
 }
 if(KitState==OrangePet::Rise){
  if(Time<KitUntil)return;
  SetKitClip(OrangePet::Stand);
 }
 if(Walk){
  if(KitState==OrangePet::Sit)SetKitClip(OrangePet::Rise);
  else SetKitClip(OrangePet::Walk);
 }else if(KitState==OrangePet::Walk || KitState==OrangePet::Stand){
  SetKitClip(OrangePet::Down);
  KitWait=FMath::Max(KitWait,KitUntil+.75f);
 }else if(KitPetPending){
  KitPetPending=false;SetKitClip(OrangePet::Pet);
  KitWait=KitUntil+.65f;
 }
}

