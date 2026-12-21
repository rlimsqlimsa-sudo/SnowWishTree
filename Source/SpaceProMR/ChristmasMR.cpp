#include "ChristmasMR.h"
#include "MobileGaussianSplattingComponent.h"
#include "GaussianSplatMobileAsset.h"
#include "PropSnowFloor.h"
#include "Engine/SkeletalMesh.h"
#include "PICO_HandTrackingComponent.h"
#if PLATFORM_ANDROID
#include <jni.h>
static TAtomic<bool> GChristmasRestart(false);
extern "C" JNIEXPORT void JNICALL Java_com_epicgames_unreal_GameActivity_nativeChristmasRestart(JNIEnv*, jclass)
{
 GChristmasRestart.Store(true);
}
#endif
#include "FawnSnowRoute.h"
#include "UnrealClient.h"
#include "ChristmasRules.h"
#include "ChristmasRoom.h"
#include "ChristmasSnowMath.h"
#include "ChristmasBulbCenters.h"
#include "ProceduralMeshComponent.h"
#include "KismetProceduralMeshLibrary.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWave.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HeadMountedDisplayFunctionLibrary.h"
#include "OpenXRBlueprintFunctionLibrary.h"
#include "InputCoreTypes.h"
#include "Components/InputComponent.h"
#include "EnhancedInputComponent.h"
#include "InputAction.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/ConstructorHelpers.h"
#include "Modules/ModuleManager.h"
IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, SpaceProMR, "SpaceProMR");

static const FLinearColor Gold(1,.63,.07),Red(.8,.025,.04),Green(.025,.23,.085),White(.9,.95,1);
static const TCHAR* Sphere=TEXT("/Engine/BasicShapes/Sphere.Sphere");
static const TCHAR* Cube=TEXT("/Engine/BasicShapes/Cube.Cube");
static const TCHAR* Cone=TEXT("/Engine/BasicShapes/Cone.Cone");
static const TCHAR* Cylinder=TEXT("/Engine/BasicShapes/Cylinder.Cylinder");


#if PLATFORM_ANDROID
#include "Android/AndroidApplication.h"
#include <dlfcn.h>
// Only called from the dedicated Android recording thread.
extern "C" JNIEXPORT jstring JNICALL Java_com_epicgames_unreal_GameActivity_nativeGiftText(JNIEnv* Env,jclass,jstring Path,jbyteArray Audio){
 static FCriticalSection Lock;
 FScopeLock Guard(&Lock);
 static void* Lib=dlopen("libvosk.so",RTLD_NOW|RTLD_LOCAL);
 if(!Lib) return nullptr;
 auto Open=(void*(*)(const char*))dlsym(Lib,"vosk_model_new");
 auto Create=(void*(*)(void*,float))dlsym(Lib,"vosk_recognizer_new");
 auto Feed=(int(*)(void*,const char*,int))dlsym(Lib,"vosk_recognizer_accept_waveform");
 auto Final=(const char*(*)(void*))dlsym(Lib,"vosk_recognizer_final_result");
 auto Close=(void(*)(void*))dlsym(Lib,"vosk_recognizer_free");
 if(!Open || !Create || !Feed || !Final || !Close) return nullptr;
 static void* Offline=nullptr;
 if(!Offline){
  const char* Dir=Env->GetStringUTFChars(Path,nullptr);
  if(!Dir) return nullptr;
  Offline=Open(Dir);
  Env->ReleaseStringUTFChars(Path,Dir);
 }
 if(!Offline) return nullptr;
 void* Rec=Create(Offline,16000.f);
 if(!Rec) return nullptr;
 int Count=Env->GetArrayLength(Audio);
 TArray<char> Data; Data.SetNumUninitialized(Count);
 Env->GetByteArrayRegion(Audio,0,Count,reinterpret_cast<jbyte*>(Data.GetData()));
 const char* Json=Feed(Rec,Data.GetData(),Count)<0?nullptr:Final(Rec);
 jstring Out=Json?Env->NewStringUTF(Json):nullptr;
 Close(Rec);
 return Out;
}

static int WishBridge(bool Start,TArray<uint8>& Bytes) {
 JNIEnv* E=FAndroidApplication::GetJavaEnv();
 jobject A=FAndroidApplication::GetGameActivityThis();
 if(!E || !A) return -2;
 auto C=E->GetObjectClass(A);
 auto M=E->GetMethodID(C,"christmasVoice","(I)I");
 int S=M?E->CallIntMethod(A,M,Start?1:0):-2;
 if(S==3) {
  auto R=E->GetMethodID(C,"christmasResult","()[B");
  auto B=R?(jbyteArray)E->CallObjectMethod(A,R):nullptr;
  if(B) {
   Bytes.SetNumZeroed(E->GetArrayLength(B)+1);
   E->GetByteArrayRegion(B,0,Bytes.Num()-1,reinterpret_cast<jbyte*>(Bytes.GetData()));
   E->DeleteLocalRef(B);
  }
 }
 E->DeleteLocalRef(C);
 if(E->ExceptionCheck()){ E->ExceptionClear(); return -2; }
 return S;
}
#endif

AChristmasScene::AChristmasScene() {
 PrimaryActorTick.bCanEverTick=true;
 RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
 SnowWorld=CreateDefaultSubobject<UMobileGaussianSplattingComponent>(TEXT("SnowNightGaussians"));
 SnowWorld->SetupAttachment(RootComponent);
 SnowWorld->bGenerateDebugSplatsWhenNoAsset=false;
 SnowWorld->bCenterAssetAtComponentOrigin=false;
 SnowWorld->PreviewSplatDrawLimit=2100000;
 SnowWorld->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 static ConstructorHelpers::FObjectFinder<UGaussianSplatMobileAsset> GSAsset(TEXT("/Game/Christmas/Gaussians/SnowNight.SnowNight"));
 if(GSAsset.Succeeded()) SnowWorld->MobileSplatAsset=GSAsset.Object;
 ChristmasMusic=CreateDefaultSubobject<UAudioComponent>(TEXT("ChristmasMusic"));
 ChristmasMusic->SetupAttachment(RootComponent); ChristmasMusic->bAutoActivate=false;
 ChristmasMusic->bAllowSpatialization=false; ChristmasMusic->SetUISound(true);
 static ConstructorHelpers::FObjectFinder<USoundWave> MusicAsset(TEXT("/Game/Christmas/Audio/Snowlight_Carol_Loop.Snowlight_Carol_Loop"));
 if(MusicAsset.Succeeded()) ChristmasMusic->SetSound(MusicAsset.Object);
 static ConstructorHelpers::FObjectFinder<USoundWave> Motor(TEXT("/Game/Christmas/Audio/MidnightV8.MidnightV8"));
 static ConstructorHelpers::FObjectFinder<USoundWave> Meow(TEXT("/Game/Christmas/Audio/OrangeMeow.OrangeMeow"));
 EngineCue=Motor.Object;
 MeowCue=Meow.Object;
}
AActor* AChristmasScene::NewObjectAt(FVector Position) {
 AActor* A=GetWorld()->SpawnActor<AActor>();
 USceneComponent* Root=NewObject<USceneComponent>(A); A->SetRootComponent(Root);
 A->AddInstanceComponent(Root); Root->RegisterComponent(); A->SetActorLocation(Position); SceneObjects.Add(A); return A;
}
UStaticMeshComponent* AChristmasScene::Shape(AActor* Actor,const TCHAR* Mesh,FVector Location,FVector Scale,FLinearColor Color) {
 auto* C=NewObject<UStaticMeshComponent>(Actor); Actor->AddInstanceComponent(C);
 C->SetupAttachment(Actor->GetRootComponent()); C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,Mesh));
 C->SetCollisionEnabled(ECollisionEnabled::QueryOnly); C->SetCollisionResponseToAllChannels(ECR_Ignore); C->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block); C->SetCastShadow(false);
 C->SetRelativeLocation(Location); C->SetRelativeScale3D(Scale); C->RegisterComponent();
 auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Christmas/WillowBoxArt/M_SoftColor.M_SoftColor"));
 if(Base) { auto* M=UMaterialInstanceDynamic::Create(Base,C); M->SetVectorParameterValue(TEXT("Color"),Color); C->SetMaterial(0,M); }
 return C;
}
UStaticMeshComponent* AChristmasScene::Art(AActor* Actor,const TCHAR* Name,float Size,bool Center) {
 FString Path=FString::Printf(TEXT("/Game/Christmas/WillowBoxArt/%s.%s"),Name,Name);
 auto* Mesh=LoadObject<UStaticMesh>(nullptr,*Path);
 if(!Mesh) { UE_LOG(LogTemp,Error,TEXT("Missing Christmas art: %s"),Name); return nullptr; }
 auto* C=NewObject<UStaticMeshComponent>(Actor); Actor->AddInstanceComponent(C); C->SetupAttachment(Actor->GetRootComponent()); C->SetStaticMesh(Mesh);
 FBox Bounds=Mesh->GetBoundingBox(); FVector Extent=Bounds.GetSize();
 float Scale=Size/FMath::Max(1.f,float(Center?Extent.GetMax():Extent.Z));
 C->SetRelativeScale3D(FVector(Scale));
 // The imported characters face +Y; face the viewer along -X.
 C->SetRelativeRotation(FRotator(0,90,0));
 const FVector Pivot=Center?Bounds.GetCenter():FVector(Bounds.GetCenter().X,Bounds.GetCenter().Y,Bounds.Min.Z);
 C->SetRelativeLocation(-C->GetRelativeRotation().RotateVector(Pivot)*Scale);
 C->SetCollisionEnabled(ECollisionEnabled::QueryOnly); C->SetCollisionResponseToAllChannels(ECR_Ignore); C->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block); C->SetCastShadow(true); C->RegisterComponent();
 return C;
}
void AChristmasScene::MakeDecoration(AActor* A,int Kind) {
 const TCHAR* Names[]={TEXT("WBA_Decoration_StarTopper"),TEXT("WBA_Prop_CandyCane"),TEXT("WBA_Decoration_StockingCandyCane"),TEXT("WBA_Decoration_Baubles"),TEXT("WBA_Decoration_SnowmanOrnament"),TEXT("WBA_Decoration_Bow"),TEXT("WBA_Decoration_LightString"),TEXT("WBA_Prop_GiftBox_03")};
 if(Art(A,Names[Kind%8],Kind==6?42.f:18.f,true)) return;
 if(Kind==0 || Kind==4) { // star / snowflake: radial arms
  int Count=Kind==0?5:6;
  for(int i=0;i<Count;++i) {
   float Angle=2*PI*i/Count;
   auto* Arm=Shape(A,Cube,FVector(0,FMath::Cos(Angle)*3,FMath::Sin(Angle)*3),FVector(.025,.09,.018),Kind==0?Gold:White);
   Arm->SetRelativeRotation(FRotator(0,0,FMath::RadiansToDegrees(Angle)));
  }
 } else if(Kind==1) { // candy cane
  for(int i=0;i<9;++i) Shape(A,Sphere,FVector(0,0,i*1.3),FVector(.025),i%2?White:Red);
  for(int i=0;i<7;++i) { float Agl=PI*i/6; Shape(A,Sphere,FVector(0,3-3*FMath::Cos(Agl),10.4+3*FMath::Sin(Agl)),FVector(.025),i%2?Red:White); }
 } else if(Kind==2) {
  Shape(A,Cube,FVector(0,0,3),FVector(.045,.055,.12),Red);
  Shape(A,Sphere,FVector(0,3,-2),FVector(.055,.10,.045),Red);
  Shape(A,Cube,FVector(0,0,9),FVector(.05,.065,.025),White);
 } else if(Kind==3) { Shape(A,Sphere,FVector::ZeroVector,FVector(.09),Gold); Shape(A,Cylinder,FVector(0,0,5),FVector(.025,.025,.02),White); }
 else if(Kind==5) {
  for(int side : {-1,1}) { auto* Bow=Shape(A,Cone,FVector(0,side*4,0),FVector(.075,.075,.10),Red); Bow->SetRelativeRotation(FRotator(0,0,side*90)); }
  Shape(A,Sphere,FVector::ZeroVector,FVector(.035),Gold);
 } else { // self-contained string of lights; can hang in room or on tree
  for(int i=0;i<13;++i) { float Y=(i-6)*5.f; float Z=-10*FMath::Cos((i-6)*PI/12);
   Shape(A,Sphere,FVector(0,Y,Z),FVector(.024),i%3==0?Red:(i%3==1?Gold:White));
   if(i<12) Shape(A,Cube,FVector(0,Y+2.5,Z),FVector(.008,.052,.008),Green);
  }
 }
}
void AChristmasScene::BeginPlay() {
 Super::BeginPlay();
 Room=GetWorld()->SpawnActor<AChristmasRoom>();
 ScanText=NewObject<UTextRenderComponent>(this); AddInstanceComponent(ScanText); ScanText->SetupAttachment(RootComponent); ScanText->SetWorldSize(3); ScanText->SetHorizontalAlignment(EHTA_Center); ScanText->RegisterComponent();
}
void AChristmasScene::BuildScene() {
 AActor* TreeActor=NewObjectAt(Tree);
 constexpr float TreeScale=215.f/333.653625f;
 const FTransform TreeFrame(FRotator(0,90,0),FVector::ZeroVector,FVector(TreeScale));
 for(const TCHAR* Name:{TEXT("TreeBody"),TEXT("TreeWire"),TEXT("TreeGarland"),TEXT("TreeBulbs"),TEXT("TreeStar")}) {
  auto* C=NewObject<UStaticMeshComponent>(TreeActor); TreeActor->AddInstanceComponent(C); C->SetupAttachment(TreeActor->GetRootComponent());
  FString Path=FString::Printf(TEXT("/Game/Christmas/WillowBoxArt/%s.%s"),Name,Name);
  C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,*Path)); C->SetRelativeTransform(TreeFrame);
  C->SetCollisionEnabled(ECollisionEnabled::QueryOnly); C->SetCollisionResponseToAllChannels(ECR_Ignore); C->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block); C->SetCastShadow(true); C->RegisterComponent();
  if(FString(Name)==TEXT("TreeBody")) TreeSurface=C;
  if(FString(Name)==TEXT("TreeBulbs") || FString(Name)==TEXT("TreeStar")) {
   auto* M=UMaterialInstanceDynamic::Create(C->GetMaterial(0),C); C->SetMaterial(0,M); BulbMaterials.Add(M); Bulbs.Add(C);
  }
 }
 for(const FVector& P:ChristmasBulbCenters) GlowPositions.Add(Tree+TreeFrame.TransformPosition(P));
 GlowPositions.Add(Tree+TreeFrame.TransformPosition(FVector(-2.49834,9.6738,310.3268)));
 // The real mesh now receives a directional key and casts shadows onto itself,
 // gifts and snow. A small material ambient floor keeps shadowed colours readable.
 auto* Key=NewObject<UDirectionalLightComponent>(this); SceneKeyLight=Key; AddInstanceComponent(Key); Key->SetupAttachment(RootComponent); Key->SetMobility(EComponentMobility::Movable);
 Key->SetWorldRotation(FRotator(-48,Layout.Rotator().Yaw-35,0)); Key->SetLightColor(FLinearColor(1.f,.89f,.76f)); Key->SetIntensity(2.4f);
 Key->SetCastShadows(true);
#if PLATFORM_ANDROID
 Key->DynamicShadowDistanceMovableLight=450; Key->DynamicShadowCascades=1;
#else
 Key->DynamicShadowDistanceMovableLight=1000; Key->DynamicShadowCascades=2;
#endif
 Key->LightSourceAngle=5; Key->RegisterComponent();
 LightHalos=NewObject<UProceduralMeshComponent>(this); AddInstanceComponent(LightHalos); LightHalos->SetupAttachment(RootComponent); LightHalos->SetCollisionEnabled(ECollisionEnabled::NoCollision); LightHalos->SetCastShadow(false);
 LightHalos->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Christmas/WillowBoxArt/M_LightHalo.M_LightHalo")));
 LightHalos->SetMaterial(1,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Christmas/WillowBoxArt/M_MagicSpark.M_MagicSpark"))); LightHalos->RegisterComponent();
 const FVector GiftSpots[]={FVector(-48,-40,0),FVector(-72,-18,0),FVector(-44,6,0),FVector(-21,-22,0),FVector(-43,-68,0),FVector(-13,20,0),FVector(-70,-18,25),FVector(-49,-16,0),FVector(-80,-47,0)};
 for(int I=0;I<9;++I) {
  const float Height=I==6?16.f:20.f+(I%3)*5.f;
  AActor* Gift=NewObjectAt(Tree+GiftSpots[I]+FVector(12,0,0));
  if(GiftSpots[I].Z==0) FloorGifts.Add(Gift);
  FString Name=FString::Printf(TEXT("WBA_Prop_GiftBox_%02d"),1+I%5); Art(Gift,*Name,Height); Gift->SetActorRotation(FRotator(0,(I*47)%90-45,0));
 }
 BuildCatalog();
 auto* Credit=NewObject<UTextRenderComponent>(TreeActor); TreeActor->AddInstanceComponent(Credit); Credit->SetupAttachment(TreeActor->GetRootComponent()); Credit->SetRelativeLocation(FVector(-58,0,12)); Credit->SetRelativeRotation(FRotator(0,180,0)); Credit->SetWorldSize(1.6); Credit->SetHorizontalAlignment(EHTA_Center); Credit->SetText(FText::FromString(TEXT("Christmas assets by WillowBoxArt"))); Credit->RegisterComponent();
 TreeLight=NewObject<UPointLightComponent>(TreeActor); TreeActor->AddInstanceComponent(TreeLight); TreeLight->SetupAttachment(TreeActor->GetRootComponent()); TreeLight->SetRelativeLocation(FVector(0,0,120)); TreeLight->SetLightColor(Gold); TreeLight->SetIntensity(0); TreeLight->SetAttenuationRadius(240); TreeLight->SetCastShadows(false); TreeLight->RegisterComponent();
 // Put the complete arrangement into the initial viewer's horizontal coordinate frame.
 for(auto* A:SceneObjects) A->SetActorTransform(FTransform(A->GetActorRotation(),A->GetActorLocation(),A->GetActorScale3D())*Layout);
 for(auto& P:Homes) P=Layout.TransformPosition(P);
 for(auto& P:Sockets) P=Layout.TransformPosition(P);
 for(auto& P:GlowPositions) P=Layout.TransformPosition(P);
 Tree=Layout.TransformPosition(Tree); FinishPosition=Layout.TransformPosition(FinishPosition);
 PopulateGroundProps();
 BuildSkySleigh();
 Room->SetSnowCenter(Layout.GetLocation());
 DressRoom();
 if(ChristmasMusic && ChristmasMusic->Sound && !ChristmasMusic->IsPlaying()) {
  ChristmasMusic->FadeIn(2.f,.32f);
  UE_LOG(LogTemp,Display,TEXT("Christmas instrumental started: looping background music"));
 }
}
void AChristmasScene::Illuminate() {
 // Let the entire descending spell finish before another wave restarts it.
 if(!bPlaced || (LitAt>=0 && Time-LitAt<9.f)) return;
 if(SnowWorldStarted<0) { GuideWaveDone=true; UpdateGuide(); }
 LitAt=Time; SetStatus(TEXT("MERRY CHRISTMAS!"));
 UE_LOG(LogTemp,Display,TEXT("Christmas illuminate: actual bulb mesh and top star activated; halos=%d"),GlowPositions.Num());
}
void AChristmasScene::UpdateGuide() {
 if(!TutorialCard) return;
 if(SnowWorldStarted>=0){
  TutorialCard->SetVisibility(false);
  GuideStage=4;
  return;
 }
 int Count=0; for(int A:Attached) if(A>=0) ++Count;
 if(Count>0 && TurnHintAt<0) TurnHintAt=Time;
 const bool Ready=Count>=3 && (GuideTurnDone || Time-TurnHintAt>=4);
 int Next=GuideWaveDone?3:Ready?2:Count>=1?1:0;
 if(Next==2 && GuideStage!=2) WaveHintAt=Time;
 TutorialCard->SetVisibility(Next<4 && (CatalogOpen || Next>0));
 if(Next!=GuideStage && Next<4) {
  FString Path=FString::Printf(TEXT("/Game/Christmas/WillowBoxArt/M_Guide%d.M_Guide%d"),Next,Next);
  TutorialCard->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,*Path));
 }
 if(Next==3 && GuideStage!=3) UE_LOG(LogTemp,Display,TEXT("Clap hint visible=%d material=%s"),TutorialCard->IsVisible(),*GetNameSafe(TutorialCard->GetMaterial(0)));
 GuideStage=Next;
}
void AChristmasScene::SetStatus(const FString& Message) { if(Status) Status->SetText(FText::FromString(Message)); }
static bool BlocksSnowPath(const FVector& Local) {
 for(const FVector& P:SnowApproach) if(FVector::DistSquared2D(Local,P)<78.*78.) return true;
 for(const FVector& P:SnowExit) if(FVector::DistSquared2D(Local,P)<78.*78.) return true;
 return false;
}
static FVector SnowPropFoot(const FTransform& Frame,FVector World) {
 const FVector Local=Frame.InverseTransformPosition(World);
 const double X=FMath::Clamp(Local.X/20.+25.,0.,50.), Y=FMath::Clamp(Local.Y/20.+25.,0.,50.);
 const int32 I=FMath::Min(49,FMath::FloorToInt(X)),J=FMath::Min(49,FMath::FloorToInt(Y));
 auto Row=[&](int32 K) { return FMath::Lerp(double(SnowFloorCm[K][J]),double(SnowFloorCm[K][J+1]),Y-J); };
 World.Z=Frame.GetLocation().Z+FMath::Lerp(Row(I),Row(I+1),X-I)-1.5;
 return World;
}
void AChristmasScene::PopulateGroundProps() {
 if(!Room) return;
 for(int Kind=0;Kind<2;++Kind) {
  if(FeaturedProps & (1<<Kind)) continue;
  const float Side=Kind?-1.f:1.f;
  for(FVector Spot:{FVector(175,122*Side,0),FVector(147,100*Side,0),FVector(110,113*Side,0),FVector(195,86*Side,0),FVector(130,87*Side,0)}) {
   FVector Point=Layout.TransformPosition(Kind?Spot:FVector(Spot.X,Spot.Y+100,0)),Floor;
   const bool Scanned=Room->FindFloor(Point,Kind?15.f:23.f,Floor);
   if(!Scanned && Spot.X!=130) continue;
   if(Scanned) Point=Floor;
   if(BlocksSnowPath(Layout.InverseTransformPosition(Point))) continue;
   FHitResult Hit;
   const FVector Top=Point+FVector(0,0,Kind?90:135), Bottom=Point+FVector(0,0,8);
   if(Room->TracePlane(Top,Bottom,Hit) || GetWorld()->LineTraceSingleByChannel(Hit,Top,Bottom,ECC_Visibility)) continue;
   AActor* FriendProp=NewObjectAt(Point);
   FriendProp->SetActorRotation(Layout.Rotator()+FRotator(0,Side*24,0));
   Art(FriendProp,Kind?TEXT("WBA_Character_Gingerbread"):TEXT("WBA_Character_Snowman"),Kind?85:Scanned?130:106);
   GroundProps.Add(FriendProp);
   FeaturedProps|=1<<Kind;
   UE_LOG(LogTemp,Display,TEXT("Room friend kind=%d scanned=%d"),Kind,Scanned);
   break;
  }
 }
 if(!SmallSnowmanPlaced) for(FVector Offset:{FVector(85,206,0),FVector(95,246,0),FVector(70,282,0)}) {
  FVector P; if(!Room->FindFloor(Tree+Layout.TransformVectorNoScale(Offset),20.f,P)) continue;
  if(BlocksSnowPath(Layout.InverseTransformPosition(P))) continue;
  if(GroundProps.ContainsByPredicate([&](AActor* Other){return FVector::Dist2D(P,Other->GetActorLocation())<72;})) continue;
  FHitResult Hit; FCollisionQueryParams Q(SCENE_QUERY_STAT(SmallSnowman),true);
  if(GetWorld()->LineTraceSingleByChannel(Hit,P+FVector(0,0,78),P+FVector(0,0,12),ECC_Visibility,Q) || Room->TracePlane(P+FVector(0,0,78),P+FVector(0,0,12),Hit)) continue;
  AActor* Prop=NewObjectAt(P); Prop->SetActorRotation(Layout.Rotator()+FRotator(0,-28,0)); Art(Prop,TEXT("WBA_Character_Snowman"),70); GroundProps.Add(Prop); SmallSnowmanPlaced=true; break;
 }
 if(GroundProps.Num()>=13) return;
 const TCHAR* Names[]={TEXT("WBA_Character_Snowman"),TEXT("WBA_Character_Gingerbread"),TEXT("WBA_Prop_CandyCane"),TEXT("WBA_Prop_GiftBox_01"),TEXT("WBA_Prop_GiftSack")};
 const float Heights[]={130,85,95,36,60};
 // Retry as scanning reveals more floor; use nearby visible sides before the back of the room.
 for(float Radius:{260.f,320.f,390.f,460.f,210.f}) for(float Angle:{48.f,-48.f,78.f,-78.f,110.f,-110.f,150.f,-150.f}) {
  if(GroundProps.Num()>=13) return;
  FVector Local(Radius*FMath::Cos(FMath::DegreesToRadians(Angle)),Radius*FMath::Sin(FMath::DegreesToRadians(Angle)),0),P;
  int Kind=GroundProps.Num()<5?2+(GroundProps.Num()%3):(GroundProps.Num()+4)%5;
  if(Local.X>0 && Local.Y>0 && Local.Y<195) continue;
  if(Local.X>0 && Local.Y<0 && Radius>=260.f && Angle==-48.f) continue;
  if(!Room->FindFloor(Layout.TransformPosition(Local),Kind==0?28.f:18.f,P)) continue;
  if(FVector::Dist2D(P,Tree)<95 || BlocksSnowPath(Layout.InverseTransformPosition(P))) continue;
  bool Occupied=false; for(auto* Prop:GroundProps) if(FVector::Dist2D(P,Prop->GetActorLocation())<75) { Occupied=true; break; }
  if(Occupied) continue;
  FHitResult Obstacle; FCollisionQueryParams Q(SCENE_QUERY_STAT(GroundProps),true);
  // Ignore tiny floor-height errors, but keep props out of real furniture and the cabinet.
  if(GetWorld()->LineTraceSingleByChannel(Obstacle,P+FVector(0,0,Heights[Kind]+8),P+FVector(0,0,12),ECC_Visibility,Q) || Room->TracePlane(P+FVector(0,0,Heights[Kind]+8),P+FVector(0,0,12),Obstacle)) continue;
  AActor* Prop=NewObjectAt(P); const float Angles[]={-32.f,24.f,-18.f,38.f,-25.f,15.f}; Prop->SetActorRotation(Layout.Rotator()+FRotator(0,Angles[GroundProps.Num()%6],0)); Art(Prop,Names[Kind],Heights[Kind]); GroundProps.Add(Prop);
  UE_LOG(LogTemp,Display,TEXT("Ground prop placed kind=%d count=%d position=%s"),Kind,GroundProps.Num(),*P.ToString());
 }
}
void AChristmasScene::RotateTree(float Degrees) {
 if(!bPlaced || !TreeSurface || FMath::Abs(Degrees)<.001f) return;
 for(int I=0;I<Owners.Num();++I) if(Owners[I]>=0) SnapValid[I]=false;
 if(GuideStage==1) { GuideTurnAmount+=FMath::Abs(Degrees); if(GuideTurnAmount>=12) { GuideTurnDone=true; UpdateGuide(); } }
 const FQuat Turn(FVector::UpVector,FMath::DegreesToRadians(Degrees));
 auto* Body=TreeSurface->GetOwner(); Body->SetActorRotation(Turn*Body->GetActorQuat());
 for(int I=0;I<Items.Num();++I) if(IsValid(Items[I]) && Attached[I]>=0) {
  Items[I]->SetActorLocation(Tree+Turn.RotateVector(Items[I]->GetActorLocation()-Tree));
  Items[I]->SetActorRotation(Turn*Items[I]->GetActorQuat());
 }
 for(auto& P:GlowPositions) P=Tree+Turn.RotateVector(P-Tree);
 SetStatus(TEXT("TREE TURNED - DECORATE THIS SIDE"));
}
bool AChristmasScene::CanTurnTree(FVector O,FVector D) const {
 if(!bPlaced || !TreeSurface) return false;
 FHitResult Hit; FCollisionQueryParams Q(SCENE_QUERY_STAT(TreeTurnAim),true);
 if(!GetWorld()->LineTraceSingleByChannel(Hit,O,O+D*500,ECC_Visibility,Q)) return false;
 if(Hit.GetActor()==TreeSurface->GetOwner()) return true;
 int Item=Items.IndexOfByKey(Hit.GetActor()); return Item>=0 && Attached[Item]>=0;
}
void AChristmasScene::BuildCatalog() {
 FVector Center(42,-71,115);
 AActor* Cabinet=NewObjectAt(Center); CatalogPanel=Cabinet; Cabinet->Tags.Add(TEXT("ChristmasUI"));
 auto Panel=[&](FVector P,float W,float H) {
  auto* C=NewObject<UProceduralMeshComponent>(Cabinet); Cabinet->AddInstanceComponent(C); C->SetupAttachment(Cabinet->GetRootComponent()); C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetCastShadow(false); C->RegisterComponent();
  TArray<FVector> V={P+FVector(0,-W/2,-H/2),P+FVector(0,W/2,-H/2),P+FVector(0,W/2,H/2),P+FVector(0,-W/2,H/2)};
  TArray<int32> T={0,1,2,0,2,3}; TArray<FVector2D> U={FVector2D(0,1),FVector2D(1,1),FVector2D(1,0),FVector2D(0,0)};
  C->CreateMeshSection_LinearColor(0,V,T,TArray<FVector>(),U,TArray<FLinearColor>(),TArray<FProcMeshTangent>(),false);
  FString Path=TEXT("/Game/Christmas/WillowBoxArt/M_CatalogPanel.M_CatalogPanel"); C->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,*Path));
 };
 Panel(FVector(0,0,0),70,104);
 
 Status=NewObject<UTextRenderComponent>(Cabinet); Cabinet->AddInstanceComponent(Status); Status->SetupAttachment(Cabinet->GetRootComponent());
 Status->SetRelativeLocation(FVector(-5,0,53)); Status->SetRelativeRotation(FRotator(0,180,0)); Status->SetWorldSize(1.8f); Status->SetHorizontalAlignment(EHTA_Center); Status->RegisterComponent();
 Status->SetVisibility(false);
 const TCHAR* Labels[]={TEXT("STAR"),TEXT("CANDY CANE"),TEXT("STOCKING"),TEXT("BAUBLES"),TEXT("SNOWMAN"),TEXT("BOW"),TEXT("LIGHTS")};
 for(int K=0;K<8;++K) {
  FVector P=Center+FVector(-2,(K%2?1:-1)*16.1f,32.1f-(K/2)*21.55f);
  AActor* Sample=NewObjectAt(P); Sample->Tags.Add(TEXT("ChristmasUI"));
  MakeDecoration(Sample,K);
  // Uniform library previews; independent full-size meshes are created on selection.
  const float PreviewSize=K==6?.46f:.59f;
  TArray<UStaticMeshComponent*> PreviewMeshes; Sample->GetComponents(PreviewMeshes);
  for(auto* Mesh:PreviewMeshes) { Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); Mesh->SetCastShadow(false); }
  Sample->SetActorScale3D(FVector(PreviewSize));
  auto* Target=NewObject<UBoxComponent>(Sample); Sample->AddInstanceComponent(Target); Target->SetupAttachment(Sample->GetRootComponent()); Target->SetBoxExtent(FVector(12/PreviewSize,16/PreviewSize,10.5f/PreviewSize)); Target->SetCollisionEnabled(ECollisionEnabled::QueryOnly); Target->SetCollisionResponseToAllChannels(ECR_Ignore); Target->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block); Target->RegisterComponent();
  Catalog.Add(Sample);
 }
 auto* Hint=NewObjectAt(Center);
 Hint->Tags.Add(TEXT("ChristmasUI"));
 auto* Guide=NewObject<UProceduralMeshComponent>(Hint); TutorialCard=Guide; Hint->AddInstanceComponent(Guide); Guide->SetupAttachment(Hint->GetRootComponent());
 Guide->SetCollisionEnabled(ECollisionEnabled::NoCollision); Guide->SetCastShadow(false); Guide->RegisterComponent();
 TArray<FVector> GV={FVector(0,-35,54),FVector(0,35,54),FVector(0,35,71.5),FVector(0,-35,71.5)};
 TArray<int32> GT={0,1,2,0,2,3}; TArray<FVector2D> GU={FVector2D(0,1),FVector2D(1,1),FVector2D(1,0),FVector2D(0,0)};
 Guide->CreateMeshSection_LinearColor(0,GV,GT,TArray<FVector>(),GU,TArray<FLinearColor>(),TArray<FProcMeshTangent>(),false);
 UpdateGuide();
 CatalogClose=NewObjectAt(Center+FVector(-2,28,45)); CatalogClose->Tags.Add(TEXT("ChristmasUI"));
 auto* CloseHit=NewObject<UBoxComponent>(CatalogClose); CatalogClose->AddInstanceComponent(CloseHit); CloseHit->SetupAttachment(CatalogClose->GetRootComponent()); CloseHit->SetBoxExtent(FVector(4,7,7)); CloseHit->SetCollisionResponseToAllChannels(ECR_Ignore); CloseHit->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block); CloseHit->SetCollisionEnabled(ECollisionEnabled::QueryOnly); CloseHit->RegisterComponent();
 CatalogIcon=NewObjectAt(Center+FVector(-5,0,5)); CatalogIcon->Tags.Add(TEXT("ChristmasUI"));
 auto* Wreath=Art(CatalogIcon,TEXT("RodinWreath"),32,true);
 if(Wreath) { Wreath->SetRelativeRotation(FRotator(0,90,0)); Wreath->SetRelativeLocation(-Wreath->GetRelativeRotation().RotateVector(Wreath->GetStaticMesh()->GetBoundingBox().GetCenter())*Wreath->GetRelativeScale3D()); Wreath->SetCastShadow(false); }
 // Shared split-tree meshes have the snow base removed; use one common transform.
 const FQuat Tilt(FVector::ForwardVector,FMath::DegreesToRadians(-12.f));
 const FQuat MiniRotation=Tilt*FRotator(0,90,0).Quaternion();
 const FVector MiniOrigin=FVector(-4,0,1)+Tilt.RotateVector(FVector(0,0,-8));
 for(const TCHAR* Part:{TEXT("TreeBody"),TEXT("TreeWire"),TEXT("TreeGarland"),TEXT("TreeBulbs"),TEXT("TreeStar"),TEXT("TreeOrnaments")}) {
  auto* M=NewObject<UStaticMeshComponent>(CatalogIcon); CatalogIcon->AddInstanceComponent(M); M->SetupAttachment(CatalogIcon->GetRootComponent());
  FString Path=FString::Printf(TEXT("/Game/Christmas/WillowBoxArt/%s.%s"),Part,Part);
  M->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,*Path)); M->SetRelativeTransform(FTransform(MiniRotation,MiniOrigin,FVector(16.f/333.653625f))); M->SetCastShadow(false); M->SetCollisionEnabled(ECollisionEnabled::NoCollision); M->RegisterComponent();
 }
 auto* Halo=NewObject<UProceduralMeshComponent>(CatalogIcon); CatalogIcon->AddInstanceComponent(Halo); Halo->SetupAttachment(CatalogIcon->GetRootComponent()); Halo->SetCollisionEnabled(ECollisionEnabled::NoCollision); Halo->SetCastShadow(false); Halo->RegisterComponent();
 TArray<FVector> HV={FVector(-9,-25,-25),FVector(-9,25,-25),FVector(-9,25,25),FVector(-9,-25,25)};
 TArray<int32> HT={0,1,2,0,2,3}; TArray<FVector2D> HU={FVector2D(0,1),FVector2D(1,1),FVector2D(1,0),FVector2D(0,0)};
 Halo->CreateMeshSection_LinearColor(0,HV,HT,TArray<FVector>(),HU,TArray<FLinearColor>(),TArray<FProcMeshTangent>(),false);
 IconGlowMaterial=UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Christmas/WillowBoxArt/M_IconGlow.M_IconGlow")),this); Halo->SetMaterial(0,IconGlowMaterial);
 IconHand=NewObject<USceneComponent>(CatalogIcon); CatalogIcon->AddInstanceComponent(IconHand); IconHand->SetupAttachment(CatalogIcon->GetRootComponent()); IconHand->RegisterComponent();
 auto* HandMesh=Art(CatalogIcon,TEXT("PointingHand"),12,true);
 if(HandMesh) {
  HandMesh->SetRelativeRotation(FRotator(0,90,0));
  HandMesh->SetRelativeLocation(-HandMesh->GetRelativeRotation().RotateVector(HandMesh->GetStaticMesh()->GetBoundingBox().GetCenter())*HandMesh->GetRelativeScale3D());
  HandMesh->AttachToComponent(IconHand,FAttachmentTransformRules::KeepRelativeTransform);
  HandMesh->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Christmas/WillowBoxArt/M_PointingHand.M_PointingHand")));
  HandMesh->SetCastShadow(false); HandMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 }
 IconHand->SetRelativeLocation(FVector(-11,15,-15)); IconHand->SetRelativeRotation(FRotator(0,0,-28));
 IconIntro=NewObject<UProceduralMeshComponent>(CatalogIcon); CatalogIcon->AddInstanceComponent(IconIntro); IconIntro->SetupAttachment(CatalogIcon->GetRootComponent()); IconIntro->SetCollisionEnabled(ECollisionEnabled::NoCollision); IconIntro->SetCastShadow(false); IconIntro->RegisterComponent();
 TArray<FVector> IV={FVector(-3,-32,21),FVector(-3,32,21),FVector(-3,32,37),FVector(-3,-32,37)}; TArray<int32> IT={0,1,2,0,2,3}; TArray<FVector2D> IU={FVector2D(0,1),FVector2D(1,1),FVector2D(1,0),FVector2D(0,0)};
 IconIntro->CreateMeshSection_LinearColor(0,IV,IT,TArray<FVector>(),IU,TArray<FLinearColor>(),TArray<FProcMeshTangent>(),false); IconIntro->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Christmas/WillowBoxArt/M_Label9.M_Label9")));
 IconShownAt=Time;
 auto* IconHit=NewObject<UBoxComponent>(CatalogIcon); CatalogIcon->AddInstanceComponent(IconHit); IconHit->SetupAttachment(CatalogIcon->GetRootComponent()); IconHit->SetBoxExtent(FVector(15,19,19)); IconHit->SetCollisionEnabled(ECollisionEnabled::QueryOnly); IconHit->SetCollisionResponseToAllChannels(ECR_Ignore); IconHit->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block); IconHit->RegisterComponent();
 CatalogIcon->SetActorHiddenInGame(true); CatalogIcon->SetActorEnableCollision(false);
 const FQuat Facing(FVector::UpVector,FMath::DegreesToRadians(-59.4f));
 Cabinet->SetActorRotation(Facing);
 Hint->SetActorRotation(Facing);
 for(auto* Button:{CatalogClose,CatalogIcon}) { Button->SetActorLocation(Center+Facing.RotateVector(Button->GetActorLocation()-Center)); Button->SetActorRotation(Facing); }
 // Keep the collapsed wreath at its existing touch position.
 const FQuat IconFacing(FVector::UpVector,FMath::DegreesToRadians(-38.7f));
 CatalogIcon->SetActorLocationAndRotation(FVector(60,-48,115)+IconFacing.RotateVector(FVector(-5,0,5)),IconFacing);
 for(auto* Sample:Catalog) { Sample->SetActorLocation(Center+Facing.RotateVector(Sample->GetActorLocation()-Center)); Sample->SetActorRotation(Facing); }
 SetCatalogOpen(false);
}
void AChristmasScene::SetCatalogOpen(bool Open) {
 CatalogOpen=Open;
 if(Open) CatalogEverOpened=true;
 for(auto* A:{CatalogPanel,CatalogClose}) if(A) { A->SetActorHiddenInGame(!Open); A->SetActorEnableCollision(Open); }
 for(auto* A:Catalog) { A->SetActorHiddenInGame(!Open); A->SetActorEnableCollision(Open); }
 if(CatalogIcon) { CatalogIcon->SetActorHiddenInGame(Open); CatalogIcon->SetActorEnableCollision(!Open); }
 UpdateGuide();
 UpdateCatalogInvitation();
}
void AChristmasScene::UpdateCatalogInvitation() {
 if(!CatalogIcon) return;
 float Age=Time-IconShownAt;
 if(IconIntro) IconIntro->SetVisibility(SnowWorldStarted<0 && GuideStage==0 && !CatalogOpen && Age<10.f);
 if(IconHand) { IconHand->SetVisibility(!CatalogOpen && !CatalogEverOpened,true); IconHand->SetRelativeLocation(FVector(-11,15,-15+1.1f*FMath::Sin(Age*2.6f))); }
 if(IconGlowMaterial) { float Pulse=.55f+.35f*(.5f+.5f*FMath::Sin(Age*2.1f)); IconGlowMaterial->SetScalarParameterValue(TEXT("Pulse"),.8f+Pulse); }
}
int AChristmasScene::TakeFromCatalog(int Kind,int Holder) {
 if(!CatalogOpen || !Catalog.IsValidIndex(Kind)) return -1;
 int Slot=-1,Active=0; for(int I=0;I<Items.Num();++I) if(IsValid(Items[I])) ++Active; else if(Slot<0) Slot=I;
 if(Active>=48) { SetStatus(TEXT("REPOSITION AN EXISTING ORNAMENT")); return -1; }
 AActor* Item=NewObjectAt(Catalog[Kind]->GetActorLocation()); MakeDecoration(Item,Kind); Item->SetActorRotation(Layout.Rotator());
 if(Slot<0) { Slot=Items.Add(Item); Owners.Add(Holder); Attached.Add(-1); Homes.Add(Item->GetActorLocation()); ItemKinds.Add(Kind); SnapValid.Add(false); SnapTransforms.Add(FTransform::Identity); }
 else { Items[Slot]=Item; Owners[Slot]=Holder; Attached[Slot]=-1; Homes[Slot]=Item->GetActorLocation(); ItemKinds[Slot]=Kind; SnapValid[Slot]=false; }
 SetStatus(TEXT("MOVE TO TREE - RELEASE WHEN SNAPPED")); return Slot;
}
void AChristmasScene::ReturnToCatalog(int I) {
 if(!Items.IsValidIndex(I)) return;
 if(IsValid(Items[I])) { SceneObjects.Remove(Items[I]); Items[I]->Destroy(); }
 Items[I]=nullptr; Owners[I]=-1; Attached[I]=-1; SnapValid[I]=false;
 SetStatus(TEXT("RETURNED TO DECORATION LIBRARY"));
}
bool AChristmasScene::AvailableSurface(int Item,FVector P) const {
 for(int I=0;I<Items.Num();++I) if(I!=Item && IsValid(Items[I]) && Attached[I]>=0 && FVector::DistSquared(P,Items[I]->GetActorLocation())<FMath::Square(ItemKinds[Item]==6?24.f:17.f)) return false;
 return true;
}
bool AChristmasScene::SurfaceSnap(int Item,FVector O,FVector D,FTransform& Result) const {
 if(!IsValid(TreeSurface) || !Items.IsValidIndex(Item) || !IsValid(Items[Item])) return false;
 FHitResult Hit; FCollisionQueryParams Q(SCENE_QUERY_STAT(OrnamentSurface),true);
 if(!TreeSurface->LineTraceComponent(Hit,O,O+D.GetSafeNormal()*800,Q)) return false;
 if(Hit.ImpactPoint.Z<Tree.Z+28) return false;
 FHitResult Block; Q.AddIgnoredActor(Items[Item]); Q.AddIgnoredActor(TreeSurface->GetOwner());
 if(GetWorld()->LineTraceSingleByChannel(Block,O,Hit.ImpactPoint,ECC_Visibility,Q) && Block.Distance+4<FVector::Dist(O,Hit.ImpactPoint)) return false;
 FVector Normal=Hit.ImpactNormal.GetSafeNormal();
 FVector Facing=FVector(Normal.X,Normal.Y,0).GetSafeNormal();
 if(Facing.IsNearlyZero()) Facing=FVector(Hit.ImpactPoint.X-Tree.X,Hit.ImpactPoint.Y-Tree.Y,0).GetSafeNormal();
 // Follow the branch slope gently while keeping hanging ornaments upright.
 Facing=(Facing+FVector(0,0,FMath::Clamp(Normal.Z,-.35f,.35f))).GetSafeNormal();
 const FQuat Rotation=(-Facing).Rotation().Quaternion();
 // Project the mesh in its final orientation. Width/height must not create
 // a spherical exclusion zone that makes thin ornaments float off the tree.
 float InwardDepth=0;
 TArray<FVector> ContactOffsets;
 TInlineComponentArray<UStaticMeshComponent*> Meshes(Items[Item]);
 for(auto* Mesh:Meshes) if(Mesh->GetStaticMesh()) {
  const FBox Bounds=Mesh->GetStaticMesh()->GetBoundingBox();
  const FTransform Local=Mesh->GetComponentTransform().GetRelativeTransform(Items[Item]->GetActorTransform());
  for(int Corner=0;Corner<8;++Corner) {
   FVector P((Corner&1)?Bounds.Max.X:Bounds.Min.X,(Corner&2)?Bounds.Max.Y:Bounds.Min.Y,(Corner&4)?Bounds.Max.Z:Bounds.Min.Z);
   const FVector Offset=Rotation.RotateVector(Local.TransformPosition(P)*Items[Item]->GetActorScale3D());
   ContactOffsets.Add(Offset);
   float Projection=FVector::DotProduct(Offset,Facing);
   InwardDepth=FMath::Max(InwardDepth,-Projection);
  }
 }
 FVector P=Hit.ImpactPoint+Facing*ChristmasSnowMath::SurfaceClearance(InwardDepth);
 // Probe the entire ornament footprint, not just its centre ray.
 float PushOut=0;
 for(const FVector& Offset:ContactOffsets) {
  const FVector Tangent=Offset-Facing*FVector::DotProduct(Offset,Facing);
  for(float Fraction:{0.5f,1.f}) {
   const FVector Sample=P+Tangent*Fraction;
   FHitResult Branch;
   if(TreeSurface->LineTraceComponent(Branch,Sample+Facing*100,Sample-Facing*100,Q))
    PushOut=FMath::Max(PushOut,FVector::DotProduct(Branch.ImpactPoint-P,Facing)+InwardDepth+.8f);
  }
 }
 P+=Facing*PushOut;
#if !UE_BUILD_SHIPPING
 if(FParse::Param(FCommandLine::Get(),TEXT("ChristmasContactPreview"))) UE_LOG(LogTemp,Display,TEXT("Ornament contact kind=%d depth=%.2f offset=%.2f gap=0.30cm"),ItemKinds[Item],InwardDepth,ChristmasSnowMath::SurfaceClearance(InwardDepth));
#endif
 if(!AvailableSurface(Item,P)) return false;
 Result=FTransform(Rotation,P,Items[Item]->GetActorScale3D()); return true;
}
int AChristmasScene::Grab(FVector P,int Hand) {
 if(!bPlaced || !ChristmasRules::CanGrabOrnament(Hand)) return -1;
 if(Kitten && !KitHeld && Time-KitBorn>1 && (FVector::Dist(P,Kitten->GetActorLocation())<20 || FVector::Dist(P,KitMesh->GetSocketLocation(TEXT("Head")))<10)){KitHeld=true;return KitHandle;}

 if(SelectedGift<0 && !HeldPrize) {
  int Near=-1; double Best=22;
  for(int I=0;I<Boxes.Num();++I) if(!Drops[I].Opened) {
   double Dist=FVector::Dist(P,Boxes[I]->GetActorLocation()+FVector(0,0,10));
   if(Dist<Best) { Best=Dist; Near=I; }
  }
  for(int I=0;I<Prizes.Num();++I) {
   if(Prizes[I]->IsHidden() || !Prizes[I]->GetActorEnableCollision()) continue;
   double Dist=FVector::Dist(P,Prizes[I]->GetActorLocation());
   if(Dist<Best) { Best=Dist; Near=-2-I; }
  }
  if(Near!=-1) return TakeGift(Near);
 }
 if(CatalogOpen && CatalogClose && FVector::Dist(P,CatalogClose->GetActorLocation())<10) { SetCatalogOpen(false); return -2; }
 if(!CatalogOpen && CatalogIcon && FVector::Dist(P,CatalogIcon->GetActorLocation())<22) { SetCatalogOpen(true); return -2; }
 int Best=-1; float Distance=16;
 for(int i=0;i<Items.Num();++i) if(IsValid(Items[i]) && Owners[i]<0) { float D=FVector::Dist(P,Items[i]->GetActorLocation()); if(D<Distance) {Best=i;Distance=D;} }
 if(Best>=0) { Owners[Best]=Hand; Attached[Best]=-1; SnapValid[Best]=false; return Best; }
 for(int K=0;CatalogOpen && K<Catalog.Num();++K) if(FVector::Dist(P,Catalog[K]->GetActorLocation())<13) return TakeFromCatalog(K,Hand);
 return Best;
}
void AChristmasScene::MoveHeld(int Item,FVector P,bool FromRay) {
 if(Item==KitHandle){if(KitHeld)Kitten->SetActorLocation(P);return;}
 if(Item==WishHandle) {
  if(HeldPrize) HeldPrize->SetActorLocation(P);
  else if(SelectedGift>=0) WishPoint=P;
  return;
 }
 if(!Items.IsValidIndex(Item) || !IsValid(Items[Item])) return;
 if(!FromRay) {
  FVector Radial=FVector(P.X-Tree.X,P.Y-Tree.Y,0).GetSafeNormal(); if(Radial.IsNearlyZero()) Radial=-Layout.GetUnitAxis(EAxis::X);
  FVector O=FVector(Tree.X,Tree.Y,P.Z)+Radial*140;
  FTransform Candidate; SnapValid[Item]=SurfaceSnap(Item,O,-Radial,Candidate) && FVector::Dist(P,Candidate.GetLocation())<35;
  if(SnapValid[Item]) SnapTransforms[Item]=Candidate;
 }
 if(SnapValid[Item]) { Items[Item]->SetActorTransform(SnapTransforms[Item]); SetStatus(TEXT("SNAPPED TO SURFACE - RELEASE TO HANG")); }
 else Items[Item]->SetActorLocation(P);
}
int AChristmasScene::GrabRay(FVector O,FVector D,float& Distance,int Holder) {
 if(CanPet && Holder==2 && !CatalogOpen && FMath::PointDistToSegment(FawnHead,O,O+D*180)<26) {
  PetDeer(FawnHead);
  return -2;
 }
 if(!bPlaced || !ChristmasRules::CanGrabOrnament(Holder)) return -1;
 FHitResult Hit;
 if(!GetWorld()->LineTraceSingleByChannel(Hit,O,O+D*500,ECC_Visibility)) return -1;
 if(Kitten && Hit.GetActor()==Kitten && !KitHeld && Time-KitBorn>1){KitHeld=true;Distance=Holder==2?Hit.Distance:10.f;return KitHandle;}

 if(CatalogOpen && Hit.GetActor()==CatalogClose) { SetCatalogOpen(false); return -2; }
 if(!CatalogOpen && Hit.GetActor()==CatalogIcon) { SetCatalogOpen(true); return -2; }
 int GiftIndex=Boxes.IndexOfByKey(Hit.GetActor());
 int PrizeIndex=Prizes.IndexOfByKey(Hit.GetActor());
 if(GiftIndex>=0 || PrizeIndex>=0) {
  Distance=Holder==2?58.f:8.f;
  return TakeGift(GiftIndex>=0?GiftIndex:-2-PrizeIndex);
 }
 int Kind=Catalog.IndexOfByKey(Hit.GetActor());
 int I=Kind>=0?TakeFromCatalog(Kind,Holder):Items.IndexOfByKey(Hit.GetActor());
 if(Kind>=0 && I>=0) { Distance=FMath::Clamp(float(Hit.Distance),20.f,500.f); return I; }
 if(!Items.IsValidIndex(I) || Owners[I]>=0) return -1;
 Owners[I]=Holder; Attached[I]=-1; SnapValid[I]=false;
 Distance=FMath::Clamp(float(FVector::DotProduct(Items[I]->GetActorLocation()-O,D)),20.f,500.f);
 UE_LOG(LogTemp,Display,TEXT("Pointer grabbed ornament %d"),I); return I;
}
FVector AChristmasScene::DragRay(int Item,FVector O,FVector D,float Distance,bool& Snap) {
 Snap=false; if(!Items.IsValidIndex(Item) || !IsValid(Items[Item])) return O+D*Distance;
 FTransform Candidate; float Depth=FMath::Max(50.f,float(FVector::DotProduct(Tree+FVector(0,0,110)-O,D)));
 FVector Right=FVector::CrossProduct(D,FVector::UpVector).GetSafeNormal(); FVector Up=FVector::CrossProduct(Right,D).GetSafeNormal();
 const FVector2D Assist[]={FVector2D(0,0),FVector2D(6,0),FVector2D(-6,0),FVector2D(0,6),FVector2D(0,-6)};
 for(const auto& Offset:Assist) if(SurfaceSnap(Item,O,(D*Depth+Right*Offset.X+Up*Offset.Y).GetSafeNormal(),Candidate)) { Snap=true; break; }
 SnapValid[Item]=Snap; if(Snap) { SnapTransforms[Item]=Candidate; return Candidate.GetLocation(); }
 FHitResult TreeHit; FCollisionQueryParams Guard(SCENE_QUERY_STAT(OrnamentDragGuard),true);
 if(TreeSurface && TreeSurface->LineTraceComponent(TreeHit,O,O+D*Distance,Guard)) return O+D*FMath::Max(15.f,float(TreeHit.Distance)-Items[Item]->GetComponentsBoundingBox(true).GetExtent().Size()-2);
 return O+D*Distance;
}
void AChristmasScene::Release(int Item,bool AllowSnap) {
 if(Item==KitHandle){KitHeld=false;KitFall=true;KitVelocity=0;KitEnd=0;return;}
 if(Item==WishHandle) {

  HeldPrize=nullptr;
  if(VoiceStage>0) return;
  if(SelectedGift>=0) {
   auto& Drop=Drops[SelectedGift];
   Drop.Settled=false;
   Drop.From=Boxes[SelectedGift]->GetActorLocation();
   Drop.Start=Time; Drop.Duration=.8f;
   SelectedGift=-1;
  }
  return;
 }
 if(!Items.IsValidIndex(Item) || !IsValid(Items[Item])) return;
 Owners[Item]=-1;
 if(AllowSnap && SnapValid[Item] && AvailableSurface(Item,SnapTransforms[Item].GetLocation())) {
  Attached[Item]=1; Items[Item]->SetActorTransform(SnapTransforms[Item]); SnapValid[Item]=false;
  SetStatus(TEXT("ORNAMENT ATTACHED - CHOOSE ANOTHER")); UE_LOG(LogTemp,Display,TEXT("Surface attachment item=%d position=%s"),Item,*Items[Item]->GetActorLocation().ToString());
 } else ReturnToCatalog(Item);
 UpdateGuide();
}
void AChristmasScene::BuildSkySleigh() {
 SkySleigh=NewObjectAt(Layout.GetLocation());
 SkySleigh->SetActorHiddenInGame(true);
 SkySleigh->SetActorEnableCollision(false);
 auto* FlightMaterial=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Christmas/WillowBoxArt/M_SleighFill.M_SleighFill"));
 auto AddPart=[this,FlightMaterial](const TCHAR* Name,float Height,FVector Offset) {
  auto* Part=Art(SkySleigh,Name,Height);
  if(!Part) return false;
  Part->SetCastShadow(false);
  Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  if(FlightMaterial) Part->SetMaterial(0,FlightMaterial);
  Part->AddRelativeLocation(Offset);
  return true;
 };
 bool Ready=AddPart(TEXT("WBA_Vehicle_SantaSleigh"),90,FVector(65,0,0));
 Ready &= AddPart(TEXT("WBA_Character_Santa"),108,FVector(67,0,39));
 auto MakeMesh=[this]() {
  auto* Mesh=NewObject<UProceduralMeshComponent>(SkySleigh);
  SkySleigh->AddInstanceComponent(Mesh);
  Mesh->SetupAttachment(SkySleigh->GetRootComponent());
  Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Mesh->SetCastShadow(false);
  Mesh->RegisterComponent();
  return Mesh;
 };
 auto* Deer=Art(SkySleigh,TEXT("WBA_Character_Reindeer"),98);
 if(Deer) {
  TArray<int32> Faces;
  TArray<FVector> Normals;
  TArray<FVector2D> UV;
  TArray<FProcMeshTangent> Tangents;
  UKismetProceduralMeshLibrary::GetSectionFromStaticMesh(Deer->GetStaticMesh(),0,0,RestDeer,Faces,Normals,UV,Tangents);
  RunningPose=RestDeer;
  DeerNormals=PosedNormals=Normals;
  // Weld UV seam duplicates for connectivity only. The head, muzzle, eyes,
  // antlers and brows are separate islands, as are the scarf and tail.
  DeerHead.Init(false,RestDeer.Num());
  TArray<int32> Parent;
  TMap<FIntVector,int32> Weld;
  for(int32 I=0;I<RestDeer.Num();++I) {
   const FVector V=RestDeer[I]*1000.; const FIntVector Key(FMath::RoundToInt(V.X),FMath::RoundToInt(V.Y),FMath::RoundToInt(V.Z));
   Parent.Add(Weld.FindOrAdd(Key,I));
  }
  auto Root=[&](int32 I) {
   while(Parent[I]!=I) {Parent[I]=Parent[Parent[I]]; I=Parent[I];}
   return I;
  };
  for(int32 I=0;I<Faces.Num();I+=3) {
   const int32 R=Root(Faces[I]);
   Parent[Root(Faces[I+1])]=R;
   Parent[Root(Faces[I+2])]=R;
  }
  for(int32 I=0;I<RestDeer.Num();++I)
   if(RestDeer[I].Z>103) DeerHead[Root(I)]=true;
  for(int32 I=0;I<RestDeer.Num();++I) DeerHead[I]=DeerHead[Root(I)];
  UE_LOG(LogTemp,Display,TEXT("Rigid deer head vertices=%d total=%d"),DeerHead.CountSetBits(),RestDeer.Num());
  for(int Index=0;Index<2;++Index) {
   auto* Runner=MakeMesh();
   Runner->CreateMeshSection(0,RestDeer,Faces,Normals,UV,{},Tangents,false);
   Runner->SetMaterial(0,FlightMaterial?FlightMaterial:Deer->GetMaterial(0));
   Runners.Add(Runner);
  }
  Deer->DestroyComponent();
  if(!RestDeer.IsEmpty()) {
   Fawn=NewObjectAt(Layout.GetLocation());
   Fawn->SetActorHiddenInGame(true);
   Fawn->SetActorEnableCollision(false);
   FawnMesh=NewObject<UProceduralMeshComponent>(Fawn);
   Fawn->AddInstanceComponent(FawnMesh);
   FawnMesh->SetupAttachment(Fawn->GetRootComponent());
   FawnMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
   FawnMesh->SetCastShadow(false);
   FawnMesh->RegisterComponent();
   FawnMesh->CreateMeshSection(0,RestDeer,Faces,Normals,UV,{},Tangents,false);
   FawnMesh->SetMaterial(0,Runners[0]->GetMaterial(0));
  }
  FlyingReins=MakeMesh();
  if(auto* Tint=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Christmas/WillowBoxArt/M_SoftColor.M_SoftColor"))) {
   auto* Mat=UMaterialInstanceDynamic::Create(Tint,FlyingReins);
   Mat->SetVectorParameterValue(TEXT("Color"),Gold);
   FlyingReins->SetMaterial(0,Mat);
  }
 }
 Ready &= !RestDeer.IsEmpty();
 if(!Ready) { UE_LOG(LogTemp,Error,TEXT("Sleigh assembly failed")); SceneObjects.Remove(SkySleigh); SkySleigh->Destroy(); SkySleigh=nullptr; }
}

static constexpr float FawnArrival=8.f, FawnLeave=21.f, FawnEnd=32.f;

static FTransform FawnPath(float Distance) {
 const bool Inbound=Distance<0;
 const FVector* Points=Inbound?SnowApproach:SnowExit;
 const int32 Last=Inbound?UE_ARRAY_COUNT(SnowApproach)-1:UE_ARRAY_COUNT(SnowExit)-1;
 const float Param=FMath::Clamp((Inbound?Last:0)+Distance/5.f,0.f,float(Last));
 const int32 I=FMath::Min(FMath::FloorToInt(Param),Last-1);
 const FVector A=Points[I], B=Points[I+1];
 const FVector T0=I>0?B-Points[I-1]:2*(B-A);
 const FVector T1=I+1<Last?Points[I+2]-A:2*(B-A);
 const FVector Tangent=FMath::Lerp(T0,T1,Param-I);
 return FTransform(FRotator(0,Tangent.Rotation().Yaw-90,0),
                   FMath::Lerp(A,B,Param-I)-SnowExit[0]);
}

float AChristmasScene::FlightClock() const {
 return Time-VisitStarted-(IsValid(Fawn)?FawnEnd:0.f);
}

void AChristmasScene::PetDeer(FVector Hand) {
 if(Kitten && !KitHeld && FVector::Dist(Hand,KitMesh->GetSocketLocation(TEXT("Head")))<16){
  if(Time-KitTouch>.5f) KitPetPending=true;
  KitTouch=Time;
 }
 if(!CanPet || FVector::DistSquared(Hand,FawnHead)>28*28) return;
 LastPet=Time;
 PetSide=FMath::Clamp(float(Fawn->GetActorTransform().InverseTransformVectorNoScale(Hand-FawnHead).X)/20.f,-1.f,1.f);
}

void AChristmasScene::VisitPlayer(float Age) {
 if(!IsValid(Fawn) || Age<0) return;
 if(Age>=FawnEnd) {
  CanPet=false;
  if(!Fawn->IsHidden()) Fawn->SetActorHiddenInGame(true);
  return;
 }
 if(Time-LastFawnFrame<.025f) return;
 const float Delta=FMath::Min(.1f,Time-LastFawnFrame);
 LastFawnFrame=Time;
 if(!FawnArriving) {
  FawnArriving=true;
  UE_LOG(LogTemp,Display,TEXT("Christmas room: fawn approaching"));
  FawnStop=SnowExit[0];
  if(ShadowTint) {
   TArray<FVector> Points={FVector(0,-9,1)};
   TArray<FLinearColor> Colors={FLinearColor(1,1,1,.48f)};
   TArray<int32> Faces;
   for(int Corner=0;Corner<28;++Corner) {
    float Angle=Corner*2*PI/28;
    Points.Add(FVector(53*FMath::Cos(Angle),-9+76*FMath::Sin(Angle),1));
    Colors.Add(FLinearColor(1,1,1,0));
    Faces.Append({0,Corner+1,1+(Corner+1)%28});
   }
   FawnMesh->CreateMeshSection_LinearColor(1,Points,Faces,{},{},Colors,{},false);
   FawnMesh->SetMaterial(1,ShadowTint);
  }
 }
 CanPet=Age>=FawnArrival-.25f && Age<FawnLeave;
 const float In=FMath::Max(0.f,FawnArrival-Age);
 const float Out=FMath::Max(0.f,Age-FawnLeave);
 auto Ramp=[](float Duration,float AccelTime) {
  return Duration<AccelTime?.5f*Duration*Duration/AccelTime:Duration-.5f*AccelTime;
 };
 const float Travel=82*Ramp(Out,.8f)+116*Ramp(FMath::Max(0.f,Out-1.7f),1.5f);
 const float Distance=-5.f*(UE_ARRAY_COUNT(SnowApproach)-1)*Ramp(In,2.f)/7.f
                     +5.f*(UE_ARRAY_COUNT(SnowExit)-1)*Travel/(82.f*10.6f+116.f*8.55f);
 constexpr float Size=.65f, Stride=86.f;
 const float Run=FMath::SmoothStep(0.f,24.f,FMath::Abs(Distance));
 const FTransform Path=FawnPath(Distance);
 constexpr float StepDuration=.94f;
 if(Age>=FawnArrival && Age<FawnLeave) {
  const float NextPlant=FMath::CeilToFloat(SideStepClock/StepDuration-.0001f)*StepDuration;
  const bool Pause=Time-LastPet<1.6f || Age>FawnLeave-1.2f;
  SideStepClock=FMath::Min(SideStepClock+Delta,Pause?NextPlant:12*StepDuration);
 }
 const int Beat=FMath::Clamp(FMath::FloorToInt(SideStepClock/StepDuration),0,12);
 const float Fraction=FMath::Clamp(SideStepClock/StepDuration-Beat,0.f,1.f);
 auto Landing=[](int Step) {
  if(Step>=2 && Step<5) return FVector(-9,-23,0);
  if(Step==5) return FVector(6,-4,0);
  if(Step>=6 && Step<10) return FVector(-5,18,0);
  return FVector::ZeroVector;
 };
 const FVector Jump=Landing(Beat+1)-Landing(Beat);
 const float Air=FMath::Clamp((Fraction-.26f)/.44f,0.f,1.f);
 const float Lift=Jump.IsNearlyZero()?0.f:4*Air*(1-Air);
 const float Turn=Jump.IsNearlyZero()?0.f:FMath::SmoothStep(.03f,.32f,Fraction)*(1-FMath::SmoothStep(.56f,.96f,Fraction));
 const float Aim=-FMath::Sign(float(Jump.Y))*Turn;
 const float Crouch=Turn*(1-Lift);
 const FVector Offset=Landing(Beat)+Jump*Air+FVector(-5*Lift,0,0);
 const float Height=Lift*(Beat==4?10.f:Beat==5?19.f:15.f);
 const FQuat HopPose=FQuat(FVector::UpVector,Aim*.54f)*FQuat(FVector::ForwardVector,.24f*Lift*(1-2*Air));
 Fawn->SetActorTransform(FTransform(Path.GetRotation(),FawnStop+Path.GetLocation()+Offset,FVector(Size))*Layout);
 Fawn->SetActorHiddenInGame(false);
 PetLean=FMath::FInterpTo(PetLean,CanPet && Time-LastPet<1.15f?1.f:0.f,Delta,6.f);
 const FVector Neck(0,17,83);
 const float Nod=.045f*FMath::Sin(Age*3)-PetLean*(.42f+.09f*FMath::Sin(Age*5));
 const float Rub=(.58f-.011f*Offset.Y)*(1-Run)*(1-Turn)+.24f*Aim+PetLean*(.16f*FMath::Sin(Age*4)-.18f*PetSide);
 const FQuat HeadPose=FQuat(FVector::UpVector,Rub)*FQuat(FVector::ForwardVector,Nod);
 const FVector Bob(0,0,Height/Size-6*Crouch-Run*2.4f*FMath::Square(FMath::Cos(2*PI*Distance/Stride)));
 const FVector Pivot(0,0,54);
 auto Hop=[&](FVector Point) { return Pivot+HopPose.RotateVector(Point-Pivot)+Bob; };
 FawnHead=Fawn->GetActorTransform().TransformPosition(Hop(Neck+HeadPose.RotateVector(FVector(0,29,44))));
 FVector HoofShift[4];
 for(int Leg=0;Leg<4;++Leg) {
  const bool Front=Leg<2, Right=Leg%2==1;
  const float Cycle=Distance/Stride+(Front==Right?0.f:.5f);
  const float Progress=Cycle-FMath::FloorToFloat(Cycle);
  const float Swing=FMath::Clamp((Progress-.21f)/.58f,0.f,1.f);
  const float Anchor=Distance-Progress*Stride;
  const FVector Foot(Right?18:-18,Front?19:-37,0);
  auto Ground=[&](float At) {
   return Path.InverseTransformPosition(FawnPath(At).TransformPosition(Foot*Size))/Size;
  };
  const FVector Planted=FMath::Lerp(Ground(Anchor),Ground(Anchor+Stride),FMath::SmoothStep(0.f,1.f,Swing));
  HoofShift[Leg]=Run*(Planted-Foot+FVector(0,0,14*FMath::Square(FMath::Sin(PI*Swing))))-Bob;
  if(Turn>0) {
   const FVector Fold(0,Front?-9:7,Front?14:10);
   HoofShift[Leg]=Fold*Lift+(1-Lift)*HopPose.UnrotateVector(Foot-Hop(Foot)+FVector(0,0,Height/Size));
  }
 }
 for(int Vertex=0;Vertex<RestDeer.Num();++Vertex) {
  const FVector& Point=RestDeer[Vertex];
  FVector Pose=Point;
  if(DeerHead[Vertex]) {
   Pose=Neck+HeadPose.RotateVector(Point-Neck);
   PosedNormals[Vertex]=HeadPose.RotateVector(DeerNormals[Vertex]);
  } else if(Point.Z<45 && (Run>0 || Turn>0)) {
   const bool Front=Point.Y>-10;
   const FVector Shift=HoofShift[(Front?0:2)+(Point.X>0?1:0)];
   Pose+=Shift*FMath::SmoothStep(0.,33.,45.-Point.Z);
   Pose.Y+=(Front?1:-1)*Shift.Z*.42*FMath::Max(0.,1.-FMath::Abs(Point.Z-22.)/12.);
  }
  RunningPose[Vertex]=Turn>0?Hop(Pose):Pose+Bob;
 }
 FawnMesh->UpdateMeshSection(0,RunningPose,PosedNormals,{},{},{});
}

void AChristmasScene::Gallop(float Seconds) {
 if(Seconds-LastStride<.025f) return;
 LastStride=Seconds;
 constexpr int Segments=16, Ring=6;
 ReinPoints.Reset();
 const bool First=IsValid(FlyingReins) && FlyingReins->GetNumSections()==0;
 TArray<int32> Faces;
 for(int Index=0;Index<2;++Index) {
  const float Side=Index?1.f:-1.f;
  const float Phase=Seconds*8.6f+Index*1.18f+.12f*FMath::Sin(Seconds*2+Index);
  const float Lift=FMath::Cos(Phase);
  const float Glide=FMath::SmoothStep(-.95f,.72f,Lift);
  for(int Leg=0;Leg<4;++Leg) {
   const bool Front=Leg<2;
   const bool Right=Leg%2==1;
   const float Step=Phase+(Front?-.30f:.38f)+(Right?.26f:-.26f);
   const float Reach=FMath::SmoothStep(-.92f,.74f,FMath::Cos(Step));
   const float Tuck=FMath::SmoothStep(-.48f,.92f,-FMath::Cos(Step-.55f));
   const float Swing=Front?FMath::Lerp(.16f,.94f,Reach):FMath::Lerp(.33f,-.86f,Reach);
   const float Fold=Front?-1.26f*Tuck:.55f*Tuck;
   const FVector Hip(0,Front?12:-34,43), Knee(0,Front?15:-38,21);
   const FQuat Upper(FVector::ForwardVector,Swing), Lower(FVector::ForwardVector,Fold);
   for(int Vertex=0;Vertex<RestDeer.Num();++Vertex) {
    const FVector& Point=RestDeer[Vertex];
    if(Point.Z>=45 || (Point.Y>-10)!=Front || (Point.X>0)!=(Leg%2==1)) continue;
    const FVector Bent=FMath::Lerp(Point,Knee+Lower.RotateVector(Point-Knee),FMath::SmoothStep(0.,1.,(27.-Point.Z)/12.));
    RunningPose[Vertex]=FMath::Lerp(Point,Hip+Upper.RotateVector(Bent-Hip),FMath::SmoothStep(0.,1.,(45.-Point.Z)/19.));
   }
  }
  const FVector Neck(0,17,83);
  const FQuat Nod(FVector::ForwardVector,.07f*FMath::Sin(Phase-.65f));
  for(int Vertex=0;Vertex<RestDeer.Num();++Vertex) {
   const FVector& Point=RestDeer[Vertex];
   if(DeerHead[Vertex]) { RunningPose[Vertex]=Neck+Nod.RotateVector(Point-Neck); PosedNormals[Vertex]=Nod.RotateVector(DeerNormals[Vertex]); }
  }
  auto* Runner=Runners[Index];
  Runner->UpdateMeshSection(0,RunningPose,PosedNormals,{},{},{});
  const FVector Chest(-103-3*Glide,Side*39+FMath::Sin(Phase),58+13*Glide);
  const FQuat Tilt=FRotator(1.5*FMath::Sin(Phase),90,7*FMath::Sin(Phase)).Quaternion();
  const float Scale=98.f/185;
  Runner->SetRelativeTransform(FTransform(Tilt,Chest-Tilt.RotateVector(FVector(0,0,80))*Scale,FVector(Scale)));
  if(!IsValid(FlyingReins)) continue;
  const FVector Anchor(12,Side*37,54), Collar=Chest+Tilt.RotateVector(FVector(Side*14,16,1))*Scale;
  for(int Row=0;Row<=Segments;++Row) {
   const float Along=float(Row)/Segments;
   const float Weight=4*Along*(1-Along);
   const FVector Center=FMath::Lerp(Anchor,Collar,Along)+Weight*FVector(0,Side*(6+2*FMath::Sin(Phase+Along*5)),-10+3*FMath::Cos(Phase+Along*4)+.55*(Chest.Z-64));
   const int Base=ReinPoints.Num();
   for(int Col=0;Col<Ring;++Col) {
    const float Angle=2*PI*Col/Ring;
    ReinPoints.Add(Center+FVector(0,1.1*FMath::Cos(Angle),1.1*FMath::Sin(Angle)));
    if(First && Row) {
     const int Current=Base+Col, Next=Base+(Col+1)%Ring;
     Faces.Append({Current-Ring,Current,Next,Current-Ring,Next,Next-Ring});
    }
   }
  }
 }
 if(!IsValid(FlyingReins)) return;
 if(First) FlyingReins->CreateMeshSection(0,ReinPoints,Faces,{},{},{},{},false);
 else FlyingReins->UpdateMeshSection(0,ReinPoints,{},{},{},{});
}

static constexpr float ApproachTime=4.f, LapTime=17.f, ExitTime=ApproachTime+2*LapTime, FlightEnd=ExitTime+7.f;
static FTransform SleighFlightPose(float Seconds) {
 const float Orbit=FMath::Clamp(Seconds-ApproachTime,0.f,2*LapTime);
 const float Outside=Seconds-ApproachTime-Orbit;
 const float Angle=Orbit*(2.f*PI/LapTime);
 const float Wave=2.f*Angle+.6f;
 const float Speed=565*2*PI/LapTime;
 const float Rise=88*FMath::Cos(Wave)*2*PI/LapTime;
 const FVector Position(565*FMath::Cos(Angle)+45*Outside*Outside,565*FMath::Sin(Angle)+Speed*Outside,
  348+44*FMath::Sin(Wave)+5*FMath::Sin(Seconds*3)+Rise*Outside+10*Outside*Outside);
 const FVector Travel(90*Outside-Speed*FMath::Sin(Angle),Speed*FMath::Cos(Angle),Rise+20*Outside);
 FRotator Rotation=(-Travel).Rotation();
 Rotation.Roll=(7+3*FMath::Sin(Wave))*(1-FMath::SmoothStep(0.f,2.f,FMath::Abs(Outside)));
 const float Scale=FMath::SmoothStep(0.f,1.5f,Seconds)*FMath::SmoothStep(0.f,2.5f,FlightEnd-Seconds);
 return FTransform(Rotation,Position,FVector(FMath::Max(.001f,Scale)));
}

void AChristmasScene::UpdateSkySleigh(float Seconds) {
 if(!IsValid(SkySleigh) || Seconds<0) return;
 if(Seconds>=FlightEnd) {
  if(!SkySleigh->IsHidden()) {
   SkySleigh->SetActorHiddenInGame(true);
   UE_LOG(LogTemp,Display,TEXT("Sleigh completed two laps"));
   if(LitAt<0) LightHalos->ClearMeshSection(1);
  }
  return;
 }
 if(!FlightLaunched) {
  FlightFrame=Layout;
  auto* Player=UGameplayStatics::GetPlayerController(this,0);
  if(Player && Player->PlayerCameraManager) {
   auto* CameraManager=Player->PlayerCameraManager.Get();
   FVector Origin=CameraManager->GetCameraLocation();
   Origin.Z=Layout.GetLocation().Z;
   FlightFrame=FTransform(FRotator(0,CameraManager->GetCameraRotation().Yaw,0),Origin);
  }
  FlightLaunched=true;
  UE_LOG(LogTemp,Display,TEXT("Sleigh started frame=%s"),*FlightFrame.ToString());
 }
 SkySleigh->SetActorTransform(SleighFlightPose(Seconds)*FlightFrame);
 Gallop(Seconds);
 if(SkySleigh->IsHidden()) SkySleigh->SetActorHiddenInGame(false);
}

void AChristmasScene::DropGift() {
 const int I=Boxes.Num();
 FVector Target;
 for(int Attempt=0;Attempt<24;++Attempt) {
  const float Angle=FMath::DegreesToRadians((I%2?1.f:-1.f)*(42.f+FMath::Fmod(I*53.f+Attempt*31.f,125.f)));
  const float Radius=Attempt==0 && I<2?68.f:FMath::FRandRange(78.f,190.f);
  Target=FlightFrame.TransformPosition(FVector(Radius*FMath::Cos(Angle),Radius*FMath::Sin(Angle),0));
  FHitResult Hit;
  if(Room->TracePlane(Target+FVector(0,0,125),Target-FVector(0,0,20),Hit)) Target=Hit.ImpactPoint;
  else if(Attempt<18 && !Room->FindFloor(Target,10,Target)) continue;
  bool Free=FVector::Dist2D(Tree,Target)>68;
  for(const auto& D:Drops) Free &= FVector::Dist2D(D.Floor,Target)>32;
  for(auto* Prop:GroundProps) Free &= FVector::Dist2D(Prop->GetActorLocation(),Target)>45;
  for(auto* Gift:FloorGifts) Free &= FVector::Dist2D(Gift->GetActorLocation(),Target)>28;
  if(SnowWorldStarted>=0) Target=SnowPropFoot(Layout,Target);
  for(const auto& Decoration:RoomDecor) if(Decoration.Key.StartsWith(TEXT("Table"))) Free &= FVector::Dist(Target,Decoration.Value->GetActorLocation())>42;
  if(Free) break;
 }
 const FVector From=SkySleigh->GetActorTransform().TransformPosition(FVector(100,0,12));
 auto* Box=NewObjectAt(From);
 FString Name=FString::Printf(TEXT("WBA_Prop_GiftBox_%02d"),1+I%5);
 if(auto* Mesh=Art(Box,*Name,20)) {
  Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Mesh->SetCastShadow(false);
 }
 auto* HitBox=NewObject<UBoxComponent>(Box);
 Box->AddInstanceComponent(HitBox); HitBox->SetupAttachment(Box->GetRootComponent());
 HitBox->SetRelativeLocation(FVector(0,0,10)); HitBox->SetBoxExtent(FVector(12,12,11));
 HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
 HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
 HitBox->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block); HitBox->RegisterComponent();

 Boxes.Add(Box);
 Drops.Add(FDrop{From,Target,Time,FMath::FRandRange(2.1f,2.7f),FMath::FRandRange(-60.f,60.f)});
}

int AChristmasScene::TakeGift(int Index) {
 if(SelectedGift>=0 || HeldPrize) return -1;
 if(Index<=-2) {
  if(!Prizes.IsValidIndex(-2-Index)) return -1;
  AActor* Target=Prizes[-2-Index];
  if(Target==Prize && Time-RevealTime<1) return -1;
  HeldPrize=Target;
  if(Target->IsHidden() || !Target->GetActorEnableCollision()) { HeldPrize=nullptr; return -1; }
  auto& Effect=PrizeEffects[-2-Index];
  Effect.Moved=true;
  if(Effect.Car){
   if(auto* Sound=Target->FindComponentByClass<UAudioComponent>()) Sound->Stop();
   Effect.MotorAt=-1;
  }
 } else {
  if(!Boxes.IsValidIndex(Index) || Drops[Index].Opened) return -1;

  SelectedGift=Index; WishStart=Time;
  WishPoint=Boxes[Index]->GetActorLocation()+FVector(0,0,10);
 }
 return WishHandle;
}

void AChristmasScene::ShowWish(int Stage) {
 if(Stage==WishMessage) return;
 WishMessage=Stage;
 if(!WishCard) {
  WishCard=NewObject<UProceduralMeshComponent>(this);
  AddInstanceComponent(WishCard); WishCard->SetupAttachment(RootComponent);
  WishCard->SetCollisionEnabled(ECollisionEnabled::NoCollision); WishCard->SetCastShadow(false); WishCard->RegisterComponent();
  TArray<FVector> V={{0,-21,-5.25},{0,21,-5.25},{0,21,5.25},{0,-21,5.25}};
  TArray<FVector2D> UV={{0,1},{1,1},{1,0},{0,0}};
  WishCard->CreateMeshSection(0,V,{0,1,2,0,2,3},{},UV,{},{},false);
 }
 WishCard->SetVisibility(Stage>=0);
 if(Stage>=0) {
  const FString Path=FString::Printf(TEXT("/Game/Christmas/WillowBoxArt/M_Wish%d.M_Wish%d"),Stage,Stage);
  WishCard->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,*Path));
 }
}

#include "BellPet.inl"
#include "MidnightCar.inl"
void AChristmasScene::UpdatePrizes() {
 PrizeFXActive=false;
 for(int I=0;I<Prizes.Num();++I) {
  AActor* A=Prizes[I];
  if(A->IsHidden()) continue;
  PrizeFXActive=true; // Also submit an empty sparkle section on the last frame.
  auto& FX=PrizeEffects[I];
  const float Age=Time-FX.Born;
  if(A==HeldPrize || Age<1.f) continue;
  if(FX.Car){
   if(FX.MotorAt<0){
    FX.MotorAt=Time;
    FX.Anchor=A->GetActorLocation();
    auto* PC=GetWorld()->GetFirstPlayerController();
    FX.Heading=PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraRotation().Yaw : A->GetActorRotation().Yaw;
    if(EngineCue) UGameplayStatics::SpawnSoundAttached(EngineCue,A->GetRootComponent(),NAME_None,FVector::ZeroVector,EAttachLocation::KeepRelativeOffset,true,.64f);
   }
   MidnightCar::Drive(A,FX.Anchor,FX.Heading,Time-FX.MotorAt);
   continue;
  }
  if(FX.Closing<0 && Age>=10.f) {
   FX.Closing=Time;
   FX.Anchor=A->GetActorLocation();
   A->SetActorEnableCollision(false);
  }
  if(FX.Closing>=0) {
   const float T=Time-FX.Closing;
   const float Pull=FMath::SmoothStep(.08f,.86f,T);
   A->SetActorLocation(FX.Anchor+FVector(0,0,9*Pull));
   A->SetActorScale3D(FVector(FMath::Max(.001f,1.f-Pull)));
   if(T>=1.25f) {
    A->SetActorHiddenInGame(true);
    UE_LOG(LogTemp,Display,TEXT("Prize tucked away index=%d age=%.2f"),I,Age);
   }
  } else if(!FX.Moved) {
   const float Hover=FMath::SmoothStep(1.f,1.6f,Age);
   A->SetActorLocation(FX.Anchor+FVector(0,0,Hover*1.2f*FMath::Sin(Age*2.f)));
  }
 }
}

void AChristmasScene::TickGifts(float Flight) {
 if(!FlightLaunched || Flight<ApproachTime) return;
 if(Boxes.Num()<36 && Flight<ExitTime && Flight>=ApproachTime+Boxes.Num()*.8f) {
  if(Boxes.IsEmpty()) UE_LOG(LogTemp,Display,TEXT("Christmas: gift rain started after sleigh approach"));
  DropGift();
 }
 if(Boxes.IsEmpty()) return;
 auto* PC=UGameplayStatics::GetPlayerController(this,0);
 if(!PC || !PC->PlayerCameraManager) return;
 const FVector Eye=PC->PlayerCameraManager->GetCameraLocation();
 const FRotator View=PC->PlayerCameraManager->GetCameraRotation();
 const FRotator Facing(0,View.Yaw,0);
#if !UE_BUILD_SHIPPING
 const bool Test=FParse::Param(FCommandLine::Get(),TEXT("ChristmasWishPreview"));
 if(Test && Flight>=40 && Flight-GetWorld()->GetDeltaSeconds()<40) {
  int Landed=0;
  for(int I=0;I<Boxes.Num();++I)
   if(!Boxes[I]->IsHidden() && Boxes[I]->GetActorLocation().Equals(Drops[I].Floor,.01)) ++Landed;
  UE_LOG(LogTemp,Display,TEXT("Gift rain total=%d landedVisible=%d opened=%d"),Boxes.Num(),Landed,OpenedGift);
 }
 if(Test && FParse::Param(FCommandLine::Get(),TEXT("GiftGroundTest")) && Flight>36 && Prizes.Num()>0 && Prizes.Num()<36 && Time-RevealTime>3 && SelectedGift<0) {
  int I=Prizes.Num();
  FVector Center=Boxes[I]->GetActorLocation()+FVector(0,0,10);
  float Dist=0;
  const int Handle=GrabRay(Center+FVector(0,0,35),-FVector::UpVector,Dist,1);
  if(Handle==WishHandle) MoveHeld(Handle,Eye+View.Vector()*55);
  if(Handle==WishHandle) UE_LOG(LogTemp,Display,TEXT("Gift ground pick index=%d settled=%d"),I,Drops[I].Settled);
 }
 if(Test && Flight>24 && !Prize && SelectedGift<0) {
  int Handle=Grab(Boxes[0]->GetActorLocation()+FVector(0,0,10),1);
  MoveHeld(Handle,Eye+View.Vector()*55);
  UE_LOG(LogTemp,Display,TEXT("Wish test drops=%d handle=%d"),Boxes.Num(),Handle);
 }
#endif
 #if WITH_EDITOR
 if(FParse::Param(FCommandLine::Get(),TEXT("MotorSmoke"))){
  if(!Prize && SelectedGift<0){
   TakeGift(0);
   MoveHeld(WishHandle,Eye+View.Vector()*55);
   const FTCHARToUTF8 Request(TEXT("我要一辆车"));
   VoiceBytes.Reset();VoiceBytes.Append((const uint8*)Request.Get(),Request.Length()+1);
  }
  if(Prize && Time-RevealTime>4.6f){
   UE_LOG(LogTemp,Display,TEXT("MotorSmoke car=%d engine=%d meow=%d hidden=%d distance=%.1f"),PrizeEffects.Last().Car,EngineCue!=nullptr,MeowCue!=nullptr,Prize->IsHidden(),FVector::Dist(Prize->GetActorLocation(),PrizeEffects.Last().Anchor));
   FPlatformMisc::RequestExit(false);
  }
 }
 #endif
 {
  for(int I=0;I<Boxes.Num();++I) {
   auto& D=Drops[I];
   if(D.Opened || (D.Settled && I!=SelectedGift)) continue;
   const float Age=Time-D.Start;
   if(I==SelectedGift) {
    const float Hold=Time-WishStart;
    const FVector Goal=WishPoint-FVector(0,0,10);
    Boxes[I]->SetActorLocation(FMath::VInterpTo(Boxes[I]->GetActorLocation(),Goal,GetWorld()->GetDeltaSeconds(),14));
    Boxes[I]->SetActorRotation(FRotator(0,Facing.Yaw+Hold*FMath::Min(Hold,2.f)*90,0));
    continue;
   }
   if(Age>=D.Duration+.52f) {
    Boxes[I]->SetActorLocationAndRotation(D.Floor,FRotator(0,D.Yaw,0));
    D.Settled=true;
    continue;
   }
   const float T=FMath::Clamp(Age/D.Duration,0.f,1.f);
   FVector P=FMath::Lerp(D.From,D.Floor,T);
   P.Z+=(D.From.Z-D.Floor.Z+80)*T*(1-T);
   float Bounce=FMath::Clamp((Age-D.Duration)/.52f,0.f,1.f);
   P.Z+=13*FMath::Abs(FMath::Sin(Bounce*2*PI))*FMath::Square(1-Bounce);
   Boxes[I]->SetActorLocationAndRotation(P,FRotator(20*FMath::Sin(T*4*PI),D.Yaw+T*360,0));
  }

#if PLATFORM_ANDROID
  if(SelectedGift>=0 && Time-WishStart>=.6f) {
   VoiceStage=WishBridge(VoiceStage==0,VoiceBytes);
   if(VoiceStage<=0) {
    VoiceNotice=Time+5;
    Release(WishHandle,false);
   }
  }
  if(!VoiceLabel) {
   VoiceLabel=NewObject<UTextRenderComponent>(this); AddInstanceComponent(VoiceLabel);
   VoiceLabel->SetupAttachment(RootComponent); VoiceLabel->SetHorizontalAlignment(EHTA_Center);
   VoiceLabel->SetWorldSize(2.6f); VoiceLabel->SetTextRenderColor(FColor(255,222,122)); VoiceLabel->RegisterComponent();
  }
  VoiceLabel->SetVisibility(VoiceStage>0 || Time<VoiceNotice);
  VoiceLabel->SetWorldLocationAndRotation(Eye+View.RotateVector(FVector(82,0,10)),FRotator(-View.Pitch,View.Yaw+180,0));
  VoiceLabel->SetText(FText::FromString(VoiceStage==1?TEXT("Speak now - 3 seconds"):VoiceStage==2?TEXT("Making your wish..."):VoiceStage==-1?TEXT("Allow mic and pick again"):TEXT("Please try again")));
  if(VoiceStage<0) VoiceStage=0;
  bool Ready=VoiceStage==3;
#else
  bool Ready=Time-WishStart>=2.f;
#endif
  if(SelectedGift>=0 && Ready) {
   OpenedGift=SelectedGift;
   RevealTime=Time;
   RevealPoint=Boxes[SelectedGift]->GetActorLocation()+FVector(0,0,10);
   static const TCHAR* Models[]={TEXT("PresentBear"),TEXT("PresentCar"),TEXT("PresentCookies"),TEXT("PresentChocolate"),TEXT("PresentScarf"),TEXT("PresentDress"),TEXT("PresentHouse"),TEXT("PresentCamera"),TEXT("PresentRing"),TEXT("PresentPurse"),TEXT("PresentHeels"),TEXT("PresentWine")};
   struct FWordGift { const TCHAR* Word; int Index; };
   static const FWordGift Words[]={{TEXT("熊"),0},{TEXT("快乐"),0},{TEXT("开心"),0},{TEXT("拥抱"),0},{TEXT("幸福"),0},{TEXT("跑车"),1},{TEXT("汽车"),1},{TEXT("赛车"),1},{TEXT("小车"),1},{TEXT("饼干"),2},{TEXT("曲奇"),2},{TEXT("巧克力"),3},{TEXT("围巾"),4},{TEXT("裙"),5},{TEXT("房"),6},{TEXT("屋"),6},{TEXT("相机"),7},{TEXT("拍照"),7},{TEXT("戒指"),8},{TEXT("包包"),9},{TEXT("手袋"),9},{TEXT("手提包"),9},{TEXT("高跟鞋"),10},{TEXT("红酒"),11},{TEXT("葡萄酒"),11}};
   FString Spoken;
   if(VoiceBytes.Num()>1) Spoken=UTF8_TO_TCHAR(reinterpret_cast<const char*>(VoiceBytes.GetData()));
   VoiceBytes.Empty(); VoiceStage=0; VoiceNotice=-1;
   const bool PetWish=Spoken.Contains(TEXT("宠物")) || Spoken.Contains(TEXT("寵物")) || (Spoken.Contains(TEXT("猫")) && !Spoken.Contains(TEXT("熊猫"))) || Spoken.Contains(TEXT("喵")) || FParse::Param(FCommandLine::Get(),TEXT("BellPetTest"));
   if(PetWish && CallKitten(RevealPoint,Facing.Yaw)){
    Prize=Kitten; SelectedGift=-1; Drops[OpenedGift].Opened=true;
    Boxes[OpenedGift]->SetActorEnableCollision(false);
    UE_LOG(LogTemp,Display,TEXT("Bell kitten granted"));
   } else {
   int Choice=-1,Best=0;
   for(const auto& Pair:Words){
    const int Length=FCString::Strlen(Pair.Word);
    if(Length>Best && Spoken.Contains(Pair.Word)){Choice=Pair.Index;Best=Length;}
   }
   if(MidnightCar::Requested(Spoken)) Choice=1;
   if(RemainingGifts.IsEmpty()) for(int K=0;K<int(UE_ARRAY_COUNT(Models));++K) RemainingGifts.Add(K);
   if(Choice<0) Choice=RemainingGifts[FMath::RandHelper(RemainingGifts.Num())];
   RemainingGifts.RemoveSingleSwap(Choice);
   const TCHAR* Model=Models[Choice];
   Drops[OpenedGift].Opened=true;
   Boxes[OpenedGift]->SetActorEnableCollision(false);
   Prize=NewObjectAt(RevealPoint);
   Prizes.Add(Prize);
   const bool IsRing=FCString::Strcmp(Model,TEXT("PresentRing"))==0;
   PrizeEffects.Add(FPrizeEffect{Time,IsRing?4.5f:15.f,-1.f,RevealPoint+FVector(0,0,12),false});
   PrizeEffects.Last().Car=Choice==1;
   if(auto* ModelMesh=Art(Prize,Model,IsRing?4.5f:23.f,true)) {
#if WITH_EDITOR
    if(Choice==1 && FParse::Param(FCommandLine::Get(),TEXT("MotorSmoke"))){
     const auto& LOD=ModelMesh->GetStaticMesh()->GetRenderData()->LODResources[0];
     for(const auto& Sec:LOD.Sections){
      FBox B(ForceInit);
      for(uint32 J=0;J<Sec.NumTriangles*3;J++) B+=ModelMesh->GetRelativeTransform().TransformPosition(FVector(LOD.VertexBuffers.PositionVertexBuffer.VertexPosition(LOD.IndexBuffer.GetIndex(Sec.FirstIndex+J))));
      UE_LOG(LogTemp,Display,TEXT("MotorSlot %d %s"),Sec.MaterialIndex,*B.ToString());
     }
    }
#endif
    ModelMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ModelMesh->SetCastShadow(false);
   }
   auto* PickBox=NewObject<UBoxComponent>(Prize);
   Prize->AddInstanceComponent(PickBox); PickBox->SetupAttachment(Prize->GetRootComponent());
   PickBox->SetBoxExtent(FVector(IsRing?6:11)); PickBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
   PickBox->SetCollisionResponseToAllChannels(ECR_Ignore); PickBox->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
   PickBox->RegisterComponent();
   Prize->SetActorRotation(Facing);
   SelectedGift=-1;
   UE_LOG(LogTemp,Display,TEXT("Wish granted model=%s"),Model);
   }
  }
 }
 if(Prize) {
  const float Age=Time-RevealTime;
  if(Prize==Kitten && Age>=1.f && Kitten->GetActorScale3D().X<1) Kitten->SetActorScale3D(FVector::OneVector);
  if(Age<1.f) {
   const float T=FMath::SmoothStep(0.f,.85f,Age);
   Prize->SetActorScale3D(FVector(.01f+.99f*T));
   Prize->SetActorLocation(RevealPoint+FVector(0,0,12*T));
   Prize->SetActorRotation(FRotator(0,Facing.Yaw+360*T+(Prize==Kitten?180:0),0));
  }
  if(auto* Box=Boxes[OpenedGift]; !Box->IsHidden()) {
   Box->SetActorScale3D(FVector(FMath::Max(.001f,1.f-Age*2.5f)));
   if(Age>=.4f) Box->SetActorHiddenInGame(true);
  }
 }
 UpdatePrizes();
 ShowWish(VoiceStage>0?-1:SelectedGift>=0?1:Prize?(Time-RevealTime<3?2:-1):Flight<15?0:-1);
 if(WishMessage>=0) {
  const FVector Pos=Eye+View.RotateVector(FVector(82,0,21));
  WishCard->SetWorldLocationAndRotation(Pos,(Pos-Eye).Rotation());
 }
}
void AChristmasScene::UpdateSnowShadows(float Blend) {
 if(!SnowShadows) {
  SnowShadows=NewObject<UProceduralMeshComponent>(this);
  AddInstanceComponent(SnowShadows);
  SnowShadows->SetupAttachment(RootComponent);
  SnowShadows->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  SnowShadows->SetCastShadow(false);
  SnowShadows->SetTranslucentSortPriority(-5);
  SnowShadows->RegisterComponent();
  auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Christmas/WillowBoxArt/M_SnowContact.M_SnowContact"));
  if(Material) {
   ShadowTint=UMaterialInstanceDynamic::Create(Material,this);
   SnowShadows->SetMaterial(0,ShadowTint);
  }
 }
 if(!ShadowTint) return;
 if(Blend<.65f || ShadowCount<0) ShadowTint->SetScalarParameterValue(TEXT("Fade"),FMath::SmoothStep(.08f,.36f,Blend));
 const int32 Count=GroundProps.Num()+FloorGifts.Num();
 if(Count==ShadowCount) return;
 ShadowCount=Count;
 TArray<FVector> Points;
 TArray<int32> Faces;
 TArray<FLinearColor> Tints;
 const FVector Along=SceneKeyLight->GetForwardVector().GetSafeNormal2D();
 const FVector Across=FVector::CrossProduct(FVector::UpVector,Along);
 const FTransform Local=SnowShadows->GetComponentTransform().Inverse();
 auto Patch=[&](FVector Center,float Depth,float Width,float Strength) {
  constexpr int Sides=24;
  const int Base=Points.Num();
  Points.Add(Local.TransformPosition(Center));
  Tints.Add(FLinearColor(1,1,1,Strength));
  for(int Ring=1;Ring<=6;++Ring) {
   const float Radius=Ring/6.f;
   const float Alpha=Strength*FMath::Square(1-Radius*Radius);
   const int Start=Points.Num();
   for(int Corner=0;Corner<Sides;++Corner) {
    const float Angle=Corner*2*PI/Sides;
    Points.Add(Local.TransformPosition(Center+Radius*(Along*Depth*FMath::Cos(Angle)+Across*Width*FMath::Sin(Angle))));
    Tints.Add(FLinearColor(1,1,1,Alpha));
    const int Current=Start+Corner, Next=Start+(Corner+1)%Sides;
    if(Ring==1) Faces.Append({Base,Current,Next});
    else Faces.Append({Current-Sides,Current,Next,Current-Sides,Next,Next-Sides});
   }
  }
 };
 const FVector Lift(0,0,.7);
 Patch(Tree+Lift,51,47,.38f);
 Patch(Tree+Lift+Along*48,139,96,.29f);
 auto Cast=[&](AActor* Item,bool Box) {
  if(!IsValid(Item)) return;
  const FBox Bounds=Item->GetComponentsBoundingBox(true);
  if(!Bounds.IsValid) return;
  FVector Foot=Item->GetActorLocation()+Lift;
  if(Box) Foot.Z=Tree.Z+Lift.Z;
  const float Height=Bounds.GetSize().Z;
  const float Width=FMath::Clamp(float(FMath::Max(Bounds.GetExtent().X,Bounds.GetExtent().Y)),Height*.18f,Height*.78f);
  Patch(Foot,Width*1.24f,Width*1.18f,.44f);
  Patch(Foot+Along*(Height*.24),Width+Height*.41f,Width*1.18f,.24f);
 };
 for(auto* Gift:FloorGifts) Cast(Gift,true);
 for(auto* Prop:GroundProps) Cast(Prop,false);
 SnowShadows->CreateMeshSection_LinearColor(0,Points,Faces,{},{},Tints,{},false);
}

void AChristmasScene::BeginSnowWorld() {
 if(!bPlaced || SnowWorldStarted>=0 || !SnowWorld || !SnowWorld->HasValidMobileSplatAsset()) return;
 // Atlas Y-up metres -> imported Z,X,-Y centimetres -> upright UE world.
 // The reconstructed snow surface near the tree is ~0.33 m above the asset origin.
 // Align that surface, rather than the asset origin, with the scanned floor.
 SnowWorld->SetWorldLocation(Layout.TransformPosition(FVector(-800,0,-33)));
 SnowWorld->SetWorldRotation(FRotator(180,Layout.Rotator().Yaw,0));
 SnowWorldStarted=Time;
 for(auto* Prop:GroundProps) if(IsValid(Prop)) Prop->SetActorLocation(SnowPropFoot(Layout,Prop->GetActorLocation()));
 for(auto& Pair:RoomDecor) Pair.Value->SetActorHiddenInGame(true);
 for(int I=0;I<Drops.Num();++I) if(!Drops[I].Opened) {
  Drops[I].Floor=SnowPropFoot(Layout,Drops[I].Floor);
  if(Drops[I].Settled && SelectedGift!=I) Boxes[I]->SetActorLocation(Drops[I].Floor);
 }
 ShadowCount=-1;
 UpdateGuide();
 UpdateCatalogInvitation();
 if(Room) Room->HideGroundSnow();
 UE_LOG(LogTemp,Display,TEXT("Christmas GS clap transition started: duration=5 floor=%.1f guideVisible=%d"),Layout.GetLocation().Z,TutorialCard && TutorialCard->IsVisible());
}
void AChristmasScene::Tick(float Dt) {
#if PLATFORM_ANDROID
 if (GChristmasRestart.Exchange(false)) {
  UE_LOG(LogTemp, Display, TEXT("Christmas launcher re-entry: restarting level"));
  UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this, true)), true);
  return;
 }
#endif
 Super::Tick(Dt); Time+=Dt; UpdateCatalogInvitation(); TickKitten(Dt);
#if WITH_EDITOR
 if(bPlaced && FParse::Param(FCommandLine::Get(),TEXT("KittenSmoke"))){
  const FVector Start=Layout.TransformPosition(FVector(42,-54,90));
  if(!Kitten){
   if(!CallKitten(Start,Layout.Rotator().Yaw)){UE_LOG(LogTemp,Error,TEXT("KittenSmoke missing asset"));FPlatformMisc::RequestExit(false);}
   else KitBorn=Time-1.1f;
  } else {
   const float Age=Time-KitBorn;
   if(Age>=2 && Age-Dt<2){
    auto* Data=KitMesh->GetSkeletalMeshAsset()->GetResourceForRendering();
    for(int I=0;I<KitMesh->GetNumMaterials();++I)
     UE_LOG(LogTemp,Display,TEXT("KitMaterial %d %s"),I,*GetNameSafe(KitMesh->GetMaterial(I)));
    if(Data)for(const auto& Lod:Data->LODRenderData){
     for(const auto& Section:Lod.RenderSections)
      UE_LOG(LogTemp,Display,TEXT("CatSection mat=%d tris=%u"),Section.MaterialIndex,Section.NumTriangles);
    }
    UE_LOG(LogTemp,Display,TEXT("CatHead %s"),*Kitten->GetActorTransform().InverseTransformPosition(KitMesh->GetSocketLocation(TEXT("Head"))).ToString());
    PetDeer(KitMesh->GetSocketLocation(TEXT("Head")));
    UE_LOG(LogTemp,Display,TEXT("KittenSmoke floor=%.2f touch=%.2f"),Kitten->GetActorLocation().Z-Layout.GetLocation().Z,Time-KitTouch);
   }
   if(Age>=5 && Age-Dt<5){
    int HeldKit=Grab(Kitten->GetActorLocation(),1);
    MoveHeld(HeldKit,Start+FVector(0,0,15));
    UE_LOG(LogTemp,Display,TEXT("KittenSmoke handle=%d heldZ=%.2f"),HeldKit,Kitten->GetActorLocation().Z-Layout.GetLocation().Z);
    Release(HeldKit,true);
   }
   if(Age>13){
    UE_LOG(LogTemp,Display,TEXT("KittenSmoke visible=%d moved=%.2f floor=%.2f"),!Kitten->IsHidden(),FVector::Dist2D(Start,Kitten->GetActorLocation()),Kitten->GetActorLocation().Z-Layout.GetLocation().Z);
    FPlatformMisc::RequestExit(false);
   }
  }
 }
#endif


#if !UE_BUILD_SHIPPING
 if(auto* PC=UGameplayStatics::GetPlayerController(this,0); PC && PC->PlayerCameraManager) {
  const double Now=FPlatformTime::Seconds();
  const FVector Look=PC->PlayerCameraManager->GetCameraRotation().Vector();
  if(LastFrameAt>0) {
   WorstFrameMs=FMath::Max(WorstFrameMs,(Now-LastFrameAt)*1000.);
   SampleTurn+=FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(LastLook,Look),-1.,1.)));
   ++SampleFrames;
  } else FrameSampleStart=Now;
  LastFrameAt=Now; LastLook=Look;
  if(Now-FrameSampleStart>=2.) {
   UE_LOG(LogTemp,Display,TEXT("WinterFrame FPS=%.1f WorstMs=%.1f TurnDeg=%.1f"),SampleFrames/(Now-FrameSampleStart),WorstFrameMs,SampleTurn);
   FrameSampleStart=Now; SampleFrames=0; WorstFrameMs=SampleTurn=0.;
  }
 }
#endif
 if(GuideStage==1 && Time-TurnHintAt>=4) UpdateGuide();
 if(GuideStage==2 && Time-WaveHintAt>=8.f){
  GuideWaveDone=true;
  UpdateGuide();
 }
#if !UE_BUILD_SHIPPING
 if(bPlaced && Time>12 && FParse::Param(FCommandLine::Get(),TEXT("ChristmasGSPreview"))) BeginSnowWorld();
#endif
 if(SnowWorldStarted>=0 && LastSnowBlend<1.f) {
  const float Blend=FMath::SmoothStep(0.f,1.f,FMath::Clamp((Time-SnowWorldStarted)/5.f,0.f,1.f));
  SnowWorld->SetReveal(Blend,Layout.GetLocation().Z);
  LastSnowBlend=Blend;
  if(SceneKeyLight) { SceneKeyLight->SetIntensity(FMath::Lerp(2.4f,4.2f,Blend)); SceneKeyLight->SetLightColor(FMath::Lerp(FLinearColor(1.f,.89f,.76f),FLinearColor(1.f,.94f,.90f),Blend)); }
  if(Blend>=1 && VisitStarted<0) {
   VisitStarted=Time;
   UE_LOG(LogTemp,Display,TEXT("SnowNight reveal complete; starting fawn visit"));
  }
 }
 if(VisitStarted>=0 || SnowWorldStarted>=0) UpdateSnowShadows(VisitStarted>=0?1.f:LastSnowBlend);
#if WITH_EDITOR
 if(bPlaced && FParse::Param(FCommandLine::Get(),TEXT("MotorSmoke"))){
  FlightLaunched=true;FlightFrame=Layout;TickGifts(ApproachTime);
 }
#endif
 if(VisitStarted>=0) {
  VisitPlayer(Time-VisitStarted);
  const float Flight=FlightClock();
  if(Flight>=0.f) {
   UpdateSkySleigh(Flight);
   TickGifts(Flight);
  }
 }
 if(bPlaced && SnowWorldStarted<0) { PropRetry+=Dt; if(PropRetry>=3) { PropRetry=0; PopulateGroundProps(); DressRoom(); } }
#if !UE_BUILD_SHIPPING
 // Explicit device screenshot test only; ordinary launches still require a gesture/input.
 if(bPlaced && LitAt<0 && Time>12 && FParse::Param(FCommandLine::Get(),TEXT("ChristmasLightPreview"))) Illuminate();
 if(bPlaced && Time>9 && Time-Dt<=9 && FParse::Param(FCommandLine::Get(),TEXT("ChristmasInteractionPreview"))) {
  SetCatalogOpen(true);
  FVector Eye=Layout.TransformPosition(FVector(0,0,145)); float Distance=0;
  int Item=GrabRay(Eye,(Catalog[0]->GetActorLocation()-Eye).GetSafeNormal(),Distance);
  bool Snapped=false;
  if(Item>=0) {
   FVector P=DragRay(Item,Eye,(Tree+FVector(0,0,120)-Eye).GetSafeNormal(),Distance,Snapped);
   MoveHeld(Item,P,true); Release(Item,true);
  }
  bool AttachedOK=Item>=0 && IsValid(Items[Item]) && Attached[Item]>=0;
  FVector Previous=AttachedOK?Items[Item]->GetActorLocation():FVector::ZeroVector;
  RotateTree(45);
  bool Turned=AttachedOK && FVector::Dist(Previous,Items[Item]->GetActorLocation())>5;
  Room->VerifySnow(Layout.GetLocation());
  UE_LOG(LogTemp,Display,TEXT("Hardware scene regression turnedAttached=%d props=%d leftCannotGrab=%d"),Turned,GroundProps.Num(),!ChristmasRules::CanGrabOrnament(0));
  int Returned=TakeFromCatalog(1,2); Release(Returned,false);
  bool ReturnedOK=Items.IsValidIndex(Returned) && !IsValid(Items[Returned]);
  if(FParse::Param(FCommandLine::Get(),TEXT("ChristmasContactPreview"))) {
   int Ball=TakeFromCatalog(3,2); bool BallSnap=false;
   FVector P=DragRay(Ball,Eye,(Tree+FVector(0,0,150)-Eye).GetSafeNormal(),145,BallSnap);
   MoveHeld(Ball,P,true); Release(Ball,true);
   UE_LOG(LogTemp,Display,TEXT("Bauble contact regression snapped=%d attached=%d"),BallSnap,IsValid(Items[Ball]) && Attached[Ball]>=0);
  }
  UE_LOG(LogTemp,Display,TEXT("Catalog interaction check grabbed=%d snapped=%d attached=%d returned=%d catalog=%d"),Item>=0,Snapped,AttachedOK,ReturnedOK,Catalog.Num());
 }
#endif
 if(!bPlaced && Room) {
  auto* PC=UGameplayStatics::GetPlayerController(this,0);
  if(PC && PC->PlayerCameraManager) {
   FVector Eye=PC->PlayerCameraManager->GetCameraLocation(); FRotator Yaw(0,PC->PlayerCameraManager->GetCameraRotation().Yaw,0);
   ScanText->SetText(FText::FromString(Room->ScanStatus)); ScanText->SetWorldLocation(Eye+Yaw.Vector()*100); ScanText->SetWorldRotation(FRotator(0,Yaw.Yaw+180,0));
   FVector Floor;
   bool FoundFloor=Time>2 && Room->FindFloor(Eye+Yaw.Vector()*TreeDistanceCm,45,Floor);
   if(FoundFloor) {
    Layout=FTransform(Yaw,FVector(Eye.X,Eye.Y,Floor.Z)); bPlaced=true; BuildScene();
    ScanText->SetVisibility(false);
    UE_LOG(LogTemp,Display,TEXT("Christmas room placed: tree=%s ornaments=%d bulbs=%d"),*Tree.ToString(),Items.Num(),Bulbs.Num());
   } else if(GEngine) GEngine->AddOnScreenDebugMessage(901,1,FColor::White,Room->ScanStatus);
  }
 }
 if(LitAt>=0) {
  for(int I=0;I<Bulbs.Num();++I) {
   float Power=ChristmasSnowMath::LightPower(LitAt,Time,I==1?.8f:0.f);
   BulbMaterials[I]->SetScalarParameterValue(TEXT("Glow"),Power*(I==1?4.f:3.f));
  }
  if(TreeLight) TreeLight->SetIntensity(950*ChristmasSnowMath::LightPower(LitAt,Time,0));
 }
 if(LitAt>=0 || PrizeFXActive || SelectedGift>=0 || (RevealTime>=0 && Time-RevealTime<2.f) || (IsValid(SkySleigh) && !SkySleigh->IsHidden())) UpdateLightHalos();
}

void AChristmasScene::UpdateLightHalos() {
 auto* PC=UGameplayStatics::GetPlayerController(this,0); if(!PC || !PC->PlayerCameraManager || !LightHalos) return;
 const FVector Eye=PC->PlayerCameraManager->GetCameraLocation();
 TArray<FVector> V,N; TArray<int32> Tri; TArray<FVector2D> UV; TArray<FLinearColor> Colors;
 for(int I=0;LitAt>=0 && I<GlowPositions.Num();++I) {
  bool Star=I==GlowPositions.Num()-1;
  float Power=ChristmasSnowMath::LightPower(LitAt,Time,Star?.8f:(I%12)*.045f); if(Power<=0) continue;
  FVector Normal=(Eye-GlowPositions[I]).GetSafeNormal(),Right=FVector::CrossProduct(FVector::UpVector,Normal).GetSafeNormal(),Up=FVector::CrossProduct(Normal,Right);
  float R=Star?24.f:4.2f; FVector P=GlowPositions[I]+Normal*(Star?2.5f:1.1f);
  int Start=V.Num(); FVector Corners[]={P-Right*R-Up*R,P+Right*R-Up*R,P+Right*R+Up*R,P-Right*R+Up*R};
  FVector2D Coords[]={FVector2D(0,0),FVector2D(1,0),FVector2D(1,1),FVector2D(0,1)};
  for(int J=0;J<4;++J) { V.Add(Corners[J]); N.Add(Normal); UV.Add(Coords[J]); Colors.Add(FLinearColor(1.f,.58f,.12f,Power*(Star?.55f:.36f))); }
  for(int J:{0,1,2,0,2,3}) Tri.Add(Start+J);
 }
 LightHalos->CreateMeshSection_LinearColor(0,V,Tri,N,UV,Colors,TArray<FProcMeshTangent>(),false);
 V.Reset(); Tri.Reset(); N.Reset(); UV.Reset(); Colors.Reset();
 // Bounded, layered spell. All particles share one additive material/draw section.
 const float Age=Time-LitAt;
 const FLinearColor MagicColors[]={FLinearColor(1.f,.57f,.12f),FLinearColor(.18f,.75f,1.f),FLinearColor(.85f,.24f,1.f),FLinearColor(1.f,.57f,.12f)};
 auto Spark=[&](FVector P,float R,float Alpha,float Stretch=1.f,float Spin=0.f,int Tint=0,bool Star=false) {
  if(Alpha<=.005f || R<=0) return;
  FVector Normal=(Eye-P).GetSafeNormal();
  FVector Right=FVector::CrossProduct(FVector::UpVector,Normal).GetSafeNormal();
  FVector Up=FVector::CrossProduct(Normal,Right);
  const FVector X=(Right*FMath::Cos(Spin)+Up*FMath::Sin(Spin))*R*Stretch;
  const FVector Y=(Up*FMath::Cos(Spin)-Right*FMath::Sin(Spin))*R;
  const int Start=V.Num();
  FVector Corners[]={P-X-Y,P+X-Y,P+X+Y,P-X+Y};
  FVector2D Coords[]={FVector2D(0,0),FVector2D(1,0),FVector2D(1,1),FVector2D(0,1)};
  FLinearColor Color=Tint==4?FLinearColor(.86f,.95f,1.f):Tint==5?FLinearColor(1.f,.035f,.01f):MagicColors[Tint%4]; Color.A=Alpha;
  for(int J=0;J<4;++J) { V.Add(Corners[J]); N.Add(Normal); UV.Add(Coords[J]+FVector2D(Star?2.f:0.f,0)); Colors.Add(Color); }
  for(int J:{0,1,2,0,2,3}) Tri.Add(Start+J);
 };
 // Gold dust spirals toward each prize independently, then fades to a pinpoint.
 for(int I=0;I<Prizes.Num();++I) {
  if(Prizes[I]->IsHidden()) continue;
  const auto& FX=PrizeEffects[I];
  if(FX.Car && FX.MotorAt>=0){
   MidnightCar::Lights(Prizes[I],Time-FX.MotorAt,Spark);
   continue;
  }
  const float Life=Time-FX.Born;
  const float Close=FX.Closing<0?0.f:Time-FX.Closing;
  const float Pull=FMath::SmoothStep(0.f,.9f,Close);
  const float Fade=1.f-FMath::SmoothStep(.83f,1.24f,Close);
  const float R=FX.Radius;
  const FVector Center=Prizes[I]->GetActorLocation();
  const FVector Back=(Center-Eye).GetSafeNormal();
  Spark(Center+Back*R,R*(1.65f+.13f*FMath::Sin(3*Life)),.33f*Fade);
  for(int J=0;J<32;++J) {
   const float Phase=J*2.39996f+I;
   const float A=Phase+Life*(.82f+.11f*(J%5))+Pull*5.2f;
   const float Height=FMath::Sin(Phase*3.7f+Life*.94f);
   const float Radius=R*(1-Pull)*(1.04f+.23f*FMath::Cos(Phase*7)-.31f*Height*Height);
   const FVector P=Center+FVector(Radius*FMath::Cos(A),Radius*FMath::Sin(A),R*(1-Pull)*Height);
   const float Shine=FMath::Pow(FMath::Abs(FMath::Sin(Phase+Life*2)),6.f);
   Spark(P,R*(.065f+.11f*Shine)*Fade,(.14f+.78f*Shine)*Fade,1,A*.35f,0,J%5==0);
  }
  if(Close>0.f) {
   const float Flash=FMath::SmoothStep(.52f,.87f,Close)*Fade;
   Spark(Center,R*1.45f,Flash);
   Spark(Center,R*.56f,Flash*1.4f,1.5f,Close*.5f,0,true);
  }
 }
 if(!Boxes.IsEmpty() && (FlightClock()<ExitTime || SelectedGift>=0 || (Prize && Time-RevealTime<1.4f))) {
  for(int I=0;I<Boxes.Num();++I) {
   const auto& Drop=Drops[I];
   const FVector Center=Boxes[I]->GetActorLocation()+FVector(0,0,10);
   if(Drop.Opened && I!=OpenedGift) continue;
   if(I==OpenedGift) {
    float T=Time-RevealTime;
    if(T>=.67f) continue;
    for(int J=0;J<6;++J) {
     const float A=I+J*2.4f;
     Spark(Center+FVector(FMath::Cos(A),FMath::Sin(A),1.4)*T*22,3,1-T*1.5f,1,A,0,J==0);
    }
   } else if(SelectedGift==I) {
    float Hold=Time-WishStart;
    for(int J=0;J<42;++J) {
     float A=J*2.4f+Hold*5;
     Spark(Center+FVector(15*FMath::Cos(A),15*FMath::Sin(A),12*FMath::Sin(J+Hold*4)),2.f+FMath::Min(Hold,2.f),.7f,1,A,0,J%6==0);
    }
   } else if(Time-Drop.Start<Drop.Duration) {
    for(int J=1;J<=9;++J) {
     float T=(Time-Drop.Start-J*.026f)/Drop.Duration;
     if(T<0) break;
     FVector P=FMath::Lerp(Drop.From,Drop.Floor,T);
     P.Z+=(Drop.From.Z-Drop.Floor.Z+80)*T*(1-T)+10;
     Spark(P,5-J*.35f,1-J*.1f,1,J,0,J==4);
    }
   }
  }
  if(Prize && Time-RevealTime<1.4f) {
   float T=(Time-RevealTime)/1.4f;
   Spark(RevealPoint,34,1.f-T*3);
   for(int J=0;J<64;++J) {
    const float A=J*2.4f;
    Spark(RevealPoint+FVector(FMath::Cos(A),FMath::Sin(A),FMath::Sin(J*8.f)+.5)*32*T,3.5f,1-T,1,A+T,0,J%5==0);
   }
  }
 }
 if(IsValid(SkySleigh) && !SkySleigh->IsHidden()) {
  const float Flight=FlightClock();
  const FTransform Pose=SkySleigh->GetActorTransform();
  const float Visibility=Pose.GetScale3D().X;
  const float Breath=(.33f+.07f*FMath::Sin(Flight*3))*Visibility;
  for(int Side:{-1,1}) {
   Spark(Pose.TransformPosition(FVector(60,Side*44,46)),156,Breath,1.35f);
   const int DeerIndex=Side>0?1:0;
   const FTransform DeerPose=Runners[DeerIndex]->GetComponentTransform();
   Spark(DeerPose.TransformPosition(FVector(0,0,82)),110,Breath);
   const float Beat=Flight*8.6f+DeerIndex*1.18f+.12f*FMath::Sin(Flight*2+DeerIndex);
   const float Kick=.5f+.5f*FMath::Cos(Beat+1.1f);
   for(int Speck=0;Speck<48;++Speck) {
    const float Drift=FMath::Frac(Flight*1.65f+Speck*.618f);
    const FVector Dust=DeerPose.TransformPosition(FVector((21+Drift*34)*FMath::Sin(Speck*4.f),-43-Drift*152,5-Drift*(26+Speck*1.3f)));
    Spark(Dust,5+Kick*6,Visibility*(1-Drift)*(.36f+.49f*Kick));
   }
  }
  FRandomStream DustStream(29471);
  for(int Sample=0;Sample<528;++Sample) {
   const float Life=DustStream.FRandRange(1.35f,2.55f);
   const float Fade=FMath::Frac(Flight/Life+DustStream.FRand()), Delay=Fade*Life;
   const float Angle=DustStream.FRand()*2*PI;
   const float Radius=FMath::Sqrt(DustStream.FRand());
   const float Size=DustStream.FRand();
   if(Delay>Flight) continue;
   const FTransform Past=SleighFlightPose(Flight-Delay)*FlightFrame;
   const float Side=Sample%2?1.f:-1.f;
   const float Swirl=Angle+Side*Fade*(2+Size*3);
   const float Spread=Radius*(32+126*Fade);
   const float Across=Side*(32+25*Fade)+Spread*FMath::Cos(Swirl);
   const float Height=22+.78f*Spread*FMath::Sin(Swirl)-Fade*Fade*(40+Size*62);
   const FVector Glitter=Past.TransformPosition(FVector(130+Size*24,Across,Height));
   const float Twinkle=.72f+.28f*FMath::Sin(Angle+Flight*(4+Size*5));
   const bool Mist=Sample%7==0;
   const float RadiusCm=Mist?32+Size*28:5+Size*Size*12;
   const float Power=FMath::SmoothStep(0.f,.06f,Fade)*(1-Fade)*Twinkle;
   Spark(Glitter,RadiusCm,Visibility*Power*(Mist?.19f:1.f));
  }
 }
 if(LitAt>=0 && Age>=0 && Age<9.f) {
 const float Delays[]={.12f,.83f,.38f,1.31f,.61f};
 const float Durations[]={5.9f,5.1f,6.2f,4.7f,5.6f};
 const float Phases[]={0.f,.73f,2.81f,4.12f,5.6f};
 const float Turns[]={4.8f,3.7f,5.3f,4.1f,4.6f};
 const float Lengths[]={.24f,.16f,.28f,.19f,.22f};
 for(int I=0;I<960;++I) {
  const int Strand=I/192, Sample=I%192;
  const float Tail=float(Sample)/191.f;
  float Progress=(Age-Delays[Strand])/Durations[Strand]-Tail*Lengths[Strand];
  if(Progress<0 || Progress>1) continue;
  float Angle=Progress*Turns[Strand]*2*PI+Phases[Strand]+.22f*FMath::Sin(Progress*9+Strand);
  float Height=225.f*(1-Progress), Radius=38.f+Progress*82.f+Strand*2.5f+5*FMath::Sin(Progress*13+Strand);
  const float Scatter=(Sample%3==0?1.f:.4f)*(.15f+Tail);
  Radius+=FMath::Sin(I*17.31f)*Scatter*20.f;
  Height+=FMath::Cos(I*9.73f)*Scatter*15.f-Tail*Tail*15.f;
  Angle+=FMath::Sin(I*5.17f)*Scatter*.17f;
  FVector P=Tree+FVector(FMath::Cos(Angle)*Radius,FMath::Sin(Angle)*Radius,Height);
  float Fade=FMath::Min(1.f,Progress*20.f)*FMath::Min(1.f,(1-Progress)*12.f);
  float Alpha=FMath::Pow(1-Tail,1.4f)*(.8f+.2f*FMath::Square(FMath::Sin(I*13.f+Age*8.f)))*Fade;
  Spark(P,(Sample%3==0?2.5f:4.6f)*(1-.4f*Tail),Alpha*1.5f,1.f,0.f,Sample%7==0?(Strand+1)%4:Strand);
  if(Sample==0) { // Bright comet head, broad halo and fine crossed star rays.
   Spark(P,15.f,Fade*.45f,1.f,0.f,Strand);
   Spark(P,4.5f,Fade,1.f,Age*.7f+Strand,Strand,true);
  }
 }
 // Detached sparks tumble outward from the moving front and fade independently.
 for(int I=0;I<600;++I) {
  const int Strand=I%5, Cluster=I/30;
  float Born=Delays[Strand]+Cluster*.245f+.09f*FMath::Sin(I*12.7f), T=Age-Born;
  const float Life=1.6f+.6f*FMath::Abs(FMath::Sin(I*3.1f));
  if(T<0 || T>Life) continue;
  float Progress=FMath::Clamp((Born-Delays[Strand])/Durations[Strand],0.f,1.f);
  float A=Progress*Turns[Strand]*2*PI+Phases[Strand]+.22f*FMath::Sin(Progress*9+Strand);
  float R=38+Progress*82+Strand*2.5f+T*(8+16*FMath::Sin(I*7.3f));
  A+=T*(.15f+.25f*FMath::Sin(I*2.3f));
  FVector P=Tree+FVector(FMath::Cos(A)*R,FMath::Sin(A)*R,225*(1-Progress)+T*(12+12*FMath::Sin(float(I)))-T*T*16);
  float Fade=FMath::Square(1-T/Life), Twinkle=.4f+.6f*FMath::Pow(FMath::Abs(FMath::Sin(Time*9+I*4.1f)),6.f);
  const bool Star=I%9==0;
  const int Tint=Star?(I/4)%4:I%4;
  Spark(P,Star?4.5f:3.4f,Fade*Twinkle*1.6f,1.f,Age*.8f+I,Tint,Star);
  if(Star) Spark(P,8.f,Fade*Twinkle*.25f,1.f,0.f,Tint);
 }
 // Two staggered ground ripples close the spell, then leave no persistent geometry.
 for(int Ring=0;Ring<2;++Ring) {
  float T=Age-6.3f-Ring*.4f;
  if(T<0 || T>1.8f) continue;
  for(int I=0;I<96;++I) {
   float A=2*PI*I/96.f+Ring*.1f, R=95+T*45;
   Spark(Tree+FVector(FMath::Cos(A)*R,FMath::Sin(A)*R,5+FMath::Sin(A*8+T*5)*2),4.f,
         FMath::Sin(PI*T/1.8f)*(1-T/1.8f)*1.3f);
  }
 }
 }
 LightHalos->CreateMeshSection_LinearColor(1,V,Tri,N,UV,Colors,TArray<FProcMeshTangent>(),false);
}

AChristmasPawn::AChristmasPawn() {
 static ConstructorHelpers::FObjectFinder<UInputAction> Action(TEXT("/Game/Christmas/Input/IA_PointerGrab.IA_PointerGrab")); PointerAction=Action.Object;
 static ConstructorHelpers::FObjectFinder<UInputAction> Lights(TEXT("/Game/Christmas/Input/IA_LightPreview.IA_LightPreview")); LightPreviewAction=Lights.Object;
 PrimaryActorTick.bCanEverTick=true; AutoPossessPlayer=EAutoReceiveInput::Player0;
 RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("TrackingOrigin"));
 Camera=CreateDefaultSubobject<UCameraComponent>(TEXT("Camera")); Camera->SetupAttachment(RootComponent);
 PointerDot=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PointerTarget")); PointerDot->SetupAttachment(RootComponent); PointerDot->SetCollisionEnabled(ECollisionEnabled::NoCollision); PointerDot->SetCastShadow(false);
 for(int i=0;i<2;++i) { auto* D=CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("HandBeam%d"),i)); D->SetupAttachment(RootComponent); D->SetCollisionEnabled(ECollisionEnabled::NoCollision); D->SetCastShadow(false); HandBeams.Add(D); }
}
// Align each hand in its own bind frame. Preserve local lengths and bind roll.
static bool PoseTrackedHand(UHandTrackingComponentPICO* Hand,TArrayView<const FVector> Keys,bool Test=false) {
 if(!Hand->GetSkinnedAsset() || (!Test && Keys.Num()<26)) return false;
 const auto& Skeleton=Hand->GetSkinnedAsset()->GetRefSkeleton();
 const auto& Bind=Skeleton.GetRefBonePose();
 if(Bind.Num()!=Hand->BoneSpaceTransforms.Num()) return false;
 TArray<FTransform,TInlineAllocator<32>> Rest;
 for(int i=0;i<Bind.Num();++i) {
  int Parent=Skeleton.GetParentIndex(i);
  Rest.Add(Parent<0?Bind[i]:Bind[i]*Rest[Parent]);
 }
 int Bone[26];
 FVector P[26],R[26];
 FTransform Sample(FRotator(17,65,-20),FVector(60,8,120));
 for(int k=0;k<26;++k) {
  Bone[k]=Hand->GetBoneIndex(Hand->BoneMappings.FindRef(static_cast<EHandKeypoint>(k)));
  if(!Rest.IsValidIndex(Bone[k])) {
   if(Test) UE_LOG(LogTemp,Error,TEXT("Missing hand joint %d"),k);
   return false;
  }
  R[k]=Rest[Bone[k]].GetLocation();
  P[k]=Test?Sample.TransformPosition(R[k]):Keys[k];
  if(P[k].ContainsNaN()) return false;
 }
 auto Frame=[](const FVector* V){return FRotationMatrix::MakeFromXY(V[12]-V[1],V[7]-V[22]).ToQuat();};
 double Length=(P[12]-P[1]).Size();
 if(Length<4 || Length>18 || (P[7]-P[22]).Size()<2 || FVector::CrossProduct(P[12]-P[1],P[7]-P[22]).Size()<8) return false;
 FQuat Q=Frame(P)*Frame(R).Inverse();
 double Scale=Length/FMath::Max(0.01,(R[12]-R[1]).Size());
 FTransform World(Q,P[1]-Q.RotateVector(R[1]*Scale),FVector(Scale));
 auto Target=Rest;
 for(int k=2;k<26;++k) {
  int a=k%5==0?k-1:k;
  FVector Dir=Q.UnrotateVector(P[a+1]-P[a]);
  if(Dir.Size()<0.2 || Dir.Size()>12) return false;
  FQuat Swing=FQuat::FindBetweenNormals((R[a+1]-R[a]).GetSafeNormal(),Dir.GetSafeNormal());
  Target[Bone[k]].SetRotation(Swing*Rest[Bone[k]].GetRotation());
 }
 Hand->SetWorldTransform(World);
 for(int i=0;i<Bind.Num();++i) {
  int Parent=Skeleton.GetParentIndex(i);
  FTransform Local=Bind[i];
  Local.SetRotation(Parent<0?Target[i].GetRotation():Target[Parent].GetRotation().Inverse()*Target[i].GetRotation());
  Local.NormalizeRotation();
  if(Test && !Local.Equals(Bind[i],0.001)) return false;
  Hand->BoneSpaceTransforms[i]=Local;
 }
 Hand->MarkRefreshTransformDirty();
 Hand->RefreshBoneTransforms();
 return true;
}
void AChristmasPawn::BeginPlay() {
 Super::BeginPlay(); bXR=UHeadMountedDisplayFunctionLibrary::IsHeadMountedDisplayEnabled();
 UHeadMountedDisplayFunctionLibrary::SetTrackingOrigin(EHMDTrackingOrigin::LocalFloor);
#if PLATFORM_WINDOWS
 UE_LOG(LogTemp,Display,TEXT("Christmas PCVR OpenXR headset=%d simulated floor"),int(bXR));
 if(bXR) { FVector Origin=GetActorLocation(); Origin.Z=0; SetActorLocation(Origin); }
#endif
 if(!bXR) { FVector P=GetActorLocation(); P.Z=0; SetActorLocation(P); Camera->bLockToHmd=false; Camera->SetRelativeLocation(FVector(-70,0,145)); }
 Scene=GetWorld()->SpawnActor<AChristmasScene>();
 PointerDot->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,Sphere)); PointerDot->SetWorldScale3D(FVector(.035)); PointerDot->SetVisibility(false);
 if(auto* PC=Cast<APlayerController>(GetController())) { PC->bShowMouseCursor=!bXR; if(!bXR) { FInputModeGameAndUI Mode; Mode.SetHideCursorDuringCapture(false); Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock); PC->SetInputMode(Mode); } }
 for(auto* Beam:HandBeams) {
  Beam->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,Cylinder));
  Beam->SetVisibility(false);
  auto* Material=UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Christmas/WillowBoxArt/M_SoftColor.M_SoftColor")),Beam);
  Material->SetVectorParameterValue(TEXT("Color"),FLinearColor(.14f,1.8f,1.42f));
  Beam->SetMaterial(0,Material);
 }
 bool LoadHands=bXR;
#if !UE_BUILD_SHIPPING
 LoadHands |= FParse::Param(FCommandLine::Get(),TEXT("ChristmasHandsTest"));
#endif
 if(LoadHands) for(int H=0;H<2;++H) {
  auto* Hand=NewObject<UHandTrackingComponentPICO>(this);
  AddInstanceComponent(Hand); Hand->SetupAttachment(RootComponent);
  Hand->SkeletonMeshType=H==0?EHandTypePICO::HandLeft:EHandTypePICO::HandRight;
  Hand->bUseBuiltInHandMesh=true;
  Hand->AutoHide=false; Hand->AutoScaleComponent=false;
  Hand->SetCastShadow(false); Hand->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Hand->SetGenerateOverlapEvents(false); Hand->SetCanEverAffectNavigation(false);
  Hand->RegisterComponent();
  Hand->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Hand->SetComponentTickEnabled(false);
  Hand->SetHiddenInGame(false);
  Hand->SetVisibility(false);
  TrackedHands.Add(Hand);
  if(FParse::Param(FCommandLine::Get(),TEXT("ChristmasHandsTest"))) {
   bool OK=PoseTrackedHand(Hand,{},true);
   UE_LOG(LogTemp,Display,TEXT("Hand bind check %d passed=%d"),H,OK);
  }
  UE_LOG(LogTemp,Display,TEXT("Christmas hand %d mesh=%s bones=%d"),H,*GetNameSafe(Hand->GetSkinnedAsset()),Hand->GetNumBones());
 }
#if !UE_BUILD_SHIPPING
 if(!bXR && LoadHands) {
  AimBeam(1,FVector(0,0,120),FVector(100,0,120),true);
  UE_LOG(LogTemp,Display,TEXT("Hand beam test visible=%d length=%.1f"),HandBeams[1]->IsVisible(),HandBeams[1]->GetComponentScale().Z*100);
  HandBeams[1]->SetVisibility(false);
 }
#endif
}
void AChristmasPawn::AimBeam(int H,FVector Start,FVector End,bool Active) {
 auto* Beam=HandBeams[H];
 const FVector Delta=End-Start;
 const double Length=Delta.Size();
 if(!Active || Length<12. || Length>550.) { Beam->SetVisibility(false); return; }
 const FVector Axis=Delta/Length;
 const double Thickness=FMath::Clamp(.16+.0015*Length,.2,.55);
 Beam->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(Axis).ToQuat(),
    (Start+End)*.5+Axis*.75,FVector(Thickness,Thickness,Length-2.5)*.01));
 Beam->SetVisibility(true);
}
void AChristmasPawn::SetupPlayerInputComponent(UInputComponent* Input) {
 Super::SetupPlayerInputComponent(Input);
 if(auto* Enhanced=Cast<UEnhancedInputComponent>(Input)) if(LightPreviewAction) Enhanced->BindAction(LightPreviewAction,ETriggerEvent::Started,this,&AChristmasPawn::PreviewLights);
 if(auto* Enhanced=Cast<UEnhancedInputComponent>(Input)) if(PointerAction) {
  Enhanced->BindAction(PointerAction,ETriggerEvent::Started,this,&AChristmasPawn::TriggerPressed);
  Enhanced->BindAction(PointerAction,ETriggerEvent::Completed,this,&AChristmasPawn::TriggerReleased);
  Enhanced->BindAction(PointerAction,ETriggerEvent::Canceled,this,&AChristmasPawn::TriggerReleased);
 }
}
void AChristmasPawn::PreviewLights() { if(Scene) { UE_LOG(LogTemp,Display,TEXT("Christmas light preview input")); Scene->Illuminate(); } }
void AChristmasPawn::TriggerPressed() { TriggerDown=true; UE_LOG(LogTemp,Display,TEXT("Pointer enhanced action pressed")); if(Scene) Scene->SetStatus(TEXT("CLICK RECEIVED - AIM AT AN ORNAMENT")); }
void AChristmasPawn::TriggerReleased() { TriggerDown=false; UE_LOG(LogTemp,Display,TEXT("Pointer enhanced action released")); }
void AChristmasPawn::UpdatePointer() {
 auto* PC=Cast<APlayerController>(GetController()); if(!PC) return;
 FVector O=FVector::ZeroVector,D=FVector::ForwardVector; bool Valid=false,Down=false; int Source=-1;
 float X=0,Y=0; bool Touch=false; PC->GetInputTouchState(ETouchIndex::Touch1,X,Y,Touch);
 // Keep the active source until release; do not transfer a drag between inputs.
 if(PointerSource==1 || (PointerSource<0 && Touch)) { Source=1; Down=Touch; Valid=Touch && PC->DeprojectScreenPositionToWorld(X,Y,O,D); }
 else if(PointerSource==0 || (PointerSource<0 && (!bXR || PC->IsInputKeyDown(EKeys::LeftMouseButton)))) { Source=0; Down=PC->IsInputKeyDown(EKeys::LeftMouseButton); Valid=PC->DeprojectMousePositionToWorld(O,D); }
 else if(bXR) {
  Source=2; FXRMotionControllerState State;
  UHeadMountedDisplayFunctionLibrary::GetMotionControllerState(this,EXRSpaceType::UnrealWorldSpace,EControllerHand::Right,EXRControllerPoseType::Aim,State);
  Valid=State.bValid && State.TrackingStatus==ETrackingStatus::Tracked;
  O=State.ControllerLocation; D=State.ControllerRotation.GetForwardVector();
  Down=TriggerDown || PC->IsInputKeyDown(FKey(TEXT("PICO_Right_Trigger_Click"))) || PC->GetInputAnalogKeyState(FKey(TEXT("PICO_Right_Trigger_Axis")))>.55f;
 }
 D=D.GetSafeNormal();
 if(Down && !PointerDown && Valid) {
  PointerItem=Scene->GrabRay(O,D,PointerDistance); PointerSource=Source;
  if(PointerItem==-1 && Source==2) {
   float Now=GetWorld()->TimeSeconds;
   if(Now-LastEmptyTrigger<.4f) { Scene->Illuminate(); LastEmptyTrigger=-10; }
   else LastEmptyTrigger=Now;
  }
  UE_LOG(LogTemp,Display,TEXT("Pointer press source=%d item=%d"),Source,PointerItem);
 }
 bool Snap=false;
 if(Valid && Down && PointerItem>=0) {
  if(PC->WasInputKeyJustPressed(EKeys::MouseScrollUp)) PointerDistance=FMath::Min(500.f,PointerDistance+10);
  if(PC->WasInputKeyJustPressed(EKeys::MouseScrollDown)) PointerDistance=FMath::Max(20.f,PointerDistance-10);
  FVector P=Scene->DragRay(PointerItem,O,D,PointerDistance,Snap); Scene->MoveHeld(PointerItem,P,true); PointerDot->SetWorldLocation(P); PointerDot->SetVisibility(Snap && !bXR);
 } else PointerDot->SetVisibility(false);
 if(PointerDown && (!Down || !Valid)) { Scene->Release(PointerItem,ChristmasRules::CanCommitDrop(Valid,Down)); PointerItem=-1; if(!Down) PointerSource=-1; }
 PointerDown=Down;
}
void AChristmasPawn::UpdateHand(int H,bool Valid,FVector Thumb,FVector Index) {

 bool Down=ChristmasRules::Pinch(Pinching[H],Valid,FVector::Dist(Thumb,Index));
 FVector P=(Thumb+Index)*.5;
 // Shoulder-to-pinch aim lets a comfortable hand movement reach the whole tree.
 FVector Shoulder=Camera->GetComponentLocation()+Camera->GetRightVector()*(H==0?-18:18)-FVector(0,0,18);
 FVector Direction=(P-Shoulder).GetSafeNormal();
 bool Aim=Valid && FVector::Dist(P,Shoulder)>12 && FVector::DotProduct(Direction,Camera->GetForwardVector())>.1;
 FHitResult Target; FCollisionQueryParams Q(SCENE_QUERY_STAT(HandAim),false);
 bool HasTarget=Aim && GetWorld()->LineTraceSingleByChannel(Target,P,P+Direction*500,ECC_Visibility,Q);
 if(H==0) {
  bool OnTree=Aim && Scene->CanTurnTree(Shoulder,Direction);
  if(Valid && Down && !LeftTurn.wasDown) { LeftTurnAxis=Camera->GetRightVector(); LeftTurnAxis.Z=0; LeftTurnAxis.Normalize(); }
  AimBeam(H,P,HasTarget?Target.ImpactPoint:P,HasTarget && (OnTree || LeftTurn.active));
  float Degrees=LeftTurn.Step(Valid,Down,OnTree,FVector::DotProduct(P,LeftTurnAxis),GetWorld()->GetDeltaSeconds());
  if(Degrees!=0) Scene->RotateTree(Degrees);
  Pinching[H]=Down; return;
 }
 AimBeam(H,P,HasTarget?Target.ImpactPoint:P,HasTarget && Held[H]<0);
 if(Down && !Pinching[H]) {
  HandRay[H]=false; Held[H]=Scene->Grab(P,H);
  if(Held[H]==-1 && Aim) { Held[H]=Scene->GrabRay(P,Direction,HandDistance[H],H); HandRay[H]=Held[H]>=0; }
 }
 if(Down && Held[H]>=0) {
  if(Held[H]==AChristmasScene::WishHandle || Held[H]==AChristmasScene::KitHandle) { HandBeams[H]->SetVisibility(false); Scene->MoveHeld(Held[H],P+Direction*8); Pinching[H]=Down; return; }
  // Near selection also becomes a remote drag once the user points outward.
  if(Aim && !HandRay[H]) { HandRay[H]=true; HandDistance[H]=100; }
  if(HandRay[H]) {
   if(Aim) { bool Snap=false; FVector Point=Scene->DragRay(Held[H],P,Direction,HandDistance[H],Snap); Scene->MoveHeld(Held[H],Point,true); AimBeam(H,P,Point,true); }
   else { Scene->Release(Held[H],false); Held[H]=-1; }
  } else Scene->MoveHeld(Held[H],P);
 }
 if(!Down && Pinching[H]) { Scene->Release(Held[H],Valid); Held[H]=-1; HandRay[H]=false; }
 Pinching[H]=Down;
}
void AChristmasPawn::Tick(float Dt) {
 Super::Tick(Dt); if(!Scene) return;
 UpdatePointer();
 if(bXR) {
#if PLATFORM_WINDOWS
  if(auto* PC=Cast<APlayerController>(GetController())) {
   if(PC->WasInputKeyJustPressed(EKeys::L) || PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Right)) Scene->Illuminate();
   const float Turn=(PC->IsInputKeyDown(EKeys::Right)?1.f:0.f)-(PC->IsInputKeyDown(EKeys::Left)?1.f:0.f);
   if(Turn!=0) Scene->RotateTree(Turn*60.f*Dt);
  }
#endif
  if(BlendRetry>=0) BlendRetry+=Dt;
  if(BlendRetry>1) {
   BlendRetry=0;
   if(UOpenXRBlueprintFunctionLibrary::GetSupportedEnvironmentBlendModes().Contains(EOpenXREnvironmentBlendMode::AlphaBlend)) {
    UOpenXRBlueprintFunctionLibrary::SetEnvironmentBlendMode(EOpenXREnvironmentBlendMode::AlphaBlend);
    BlendRetry=-1;
   }
  }
  FVector Palms[2]{}; bool BothTracked=true;
  for(int H=0;H<2;++H) { FXRHandTrackingState State;
   UHeadMountedDisplayFunctionLibrary::GetHandTrackingState(this,EXRSpaceType::UnrealWorldSpace,H==0?EControllerHand::Left:EControllerHand::Right,State);
   bool Valid=State.bValid && State.TrackingStatus==ETrackingStatus::Tracked && State.HandKeyLocations.IsValidIndex(static_cast<int>(EHandKeypoint::IndexTip));
   const bool HasPalm=Valid && State.HandKeyLocations.IsValidIndex(static_cast<int>(EHandKeypoint::Palm));
   BothTracked &= HasPalm;
   if(HasPalm) Palms[H]=State.HandKeyLocations[static_cast<int>(EHandKeypoint::Palm)];
   if(HasPalm && Held[H]<0 && !Pinching[H]) {
    Scene->PetDeer(State.HandKeyLocations[static_cast<int>(EHandKeypoint::Palm)]);
    Scene->PetDeer(State.HandKeyLocations[static_cast<int>(EHandKeypoint::IndexTip)]);
   }
   if(TrackedHands.IsValidIndex(H)) TrackedHands[H]->SetVisibility(Valid && PoseTrackedHand(TrackedHands[H],State.HandKeyLocations));
   UpdateHand(H,Valid,Valid?State.HandKeyLocations[static_cast<int>(EHandKeypoint::ThumbTip)]:FVector::ZeroVector,Valid?State.HandKeyLocations[static_cast<int>(EHandKeypoint::IndexTip)]:FVector::ZeroVector);
   if(H!=1) continue;
   const FVector Palm=HasPalm?State.HandKeyLocations[static_cast<int>(EHandKeypoint::Palm)]:FVector::ZeroVector;
   const FVector Offset=Palm-Camera->GetComponentLocation();
   int Extended=0;
   if(HasPalm) for(EHandKeypoint Tip:{EHandKeypoint::IndexTip,EHandKeypoint::MiddleTip,EHandKeypoint::RingTip,EHandKeypoint::LittleTip}) {
    const int K=static_cast<int>(Tip);
    if(State.HandKeyLocations.IsValidIndex(K) && FVector::Dist(Palm,State.HandKeyLocations[K])>7.f) ++Extended;
   }
   const bool Open=HasPalm && Scene->IsPlaced() && !Pinching[H] && Held[H]<0 && PointerItem<0
     && Extended>=2 && Offset.Z>-65 && Offset.Z<55;
   // Integrate sideways motion in the current view without counting head rotation.
   if(Open && WaveTracking)
    WaveTravel+=FVector::DotProduct(Offset-LastPalmOffset,Camera->GetRightVector().GetSafeNormal2D());
   else WaveTravel=0;
   LastPalmOffset=Offset; WaveTracking=Open;
   if(RightWave.Step(HasPalm,Open,WaveTravel,Dt)) {
    UE_LOG(LogTemp,Display,TEXT("Christmas right wave detected"));
    Scene->Illuminate();
   }
  }
  const bool Free=!Pinching[0] && !Pinching[1] && Held[0]<0 && Held[1]<0 && PointerItem<0 && !LeftTurn.active;
  if(Clap.Step(BothTracked && Scene->IsPlaced(),Free,FVector::Dist(Palms[0],Palms[1]),Dt)) Scene->BeginSnowWorld();
 } else if(auto* PC=Cast<APlayerController>(GetController())) {
  if(PC->WasInputKeyJustPressed(EKeys::C)) Scene->BeginSnowWorld();
  float X,Y; PC->GetInputMouseDelta(X,Y);
  if(PC->IsInputKeyDown(EKeys::RightMouseButton)) { FRotator R=Camera->GetRelativeRotation(); R.Yaw+=X*.2; R.Pitch=FMath::Clamp(R.Pitch+Y*.2,-85.f,85.f); Camera->SetRelativeRotation(R); }
  FVector Motion=Camera->GetForwardVector()*((PC->IsInputKeyDown(EKeys::W)?1:0)-(PC->IsInputKeyDown(EKeys::S)?1:0))+Camera->GetRightVector()*((PC->IsInputKeyDown(EKeys::D)?1:0)-(PC->IsInputKeyDown(EKeys::A)?1:0));
  AddActorWorldOffset(Motion*Dt*90);
  if(PC->WasInputKeyJustPressed(EKeys::MouseScrollUp)) Reach=FMath::Min(Reach+10,250.f);
  if(PC->WasInputKeyJustPressed(EKeys::MouseScrollDown)) Reach=FMath::Max(Reach-10,20.f);
  if(PC->WasInputKeyJustPressed(EKeys::L)) Scene->Illuminate();
 }
}
AChristmasGameMode::AChristmasGameMode() { DefaultPawnClass=AChristmasPawn::StaticClass(); }


















