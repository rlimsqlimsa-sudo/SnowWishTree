namespace MidnightCar {
static bool Requested(const FString& Words){
 return Words.Contains(TEXT("辆车")) || Words.Contains(TEXT("輛車")) ||
        Words.Contains(TEXT("轿车")) || Words.Contains(TEXT("黑车")) ||
        Words.Contains(TEXT("跑車")) || Words.Contains(TEXT("汽車")) ||
        Words.EndsWith(TEXT("要车")) || Words==TEXT("车") || Words==TEXT("車");
}

// Centimetres relative to the reveal. The car starts across the view, then banks away.
static constexpr float Launch=1.16f;
static void Drive(AActor* Car,FVector Origin,float Heading,float T){
 const float U=FMath::Clamp((T-Launch)/1.85f,0.f,1.f);
 const float S=U*U;
 const float Turn=FMath::SmoothStep(.58f,Launch,T);
 // The headlights are on local -X. Align that axis to dOffset/dS.
 const FVector Tangent(420*S,128,0);
 const float Yaw=FMath::Lerp(-18.f,float(Tangent.Rotation().Yaw)-180.f,Turn);
 const float Kick=FMath::Sin(PI*FMath::Min(1.f,U*5));
 const FVector Offset(210*S*S,128*S,4*S+.36*Kick);
#if WITH_EDITOR
 const FVector Before=Car->GetActorLocation();
#endif
 Car->SetActorLocationAndRotation(Origin+FRotator(0,Heading,0).RotateVector(Offset),
  FRotator(-4*Kick,Heading+Yaw,4*FMath::Sin(U*PI)));
#if WITH_EDITOR
 const FVector Travel=Car->GetActorLocation()-Before;
 if(U>0 && Travel.Size2D()>.05)
  ensureMsgf(FVector::DotProduct(Travel.GetSafeNormal2D(),-Car->GetActorForwardVector())>.95,TEXT("Car headlights diverged from travel"));
#endif
 if(T>=Launch && Car->GetActorEnableCollision()) Car->SetActorEnableCollision(false);
 const float Fade=FMath::SmoothStep(.68f,1.f,U);
 if(Fade>0) Car->SetActorScale3D(FVector(1-.98f*Fade));
 if(U>=1.f) Car->SetActorHiddenInGame(true);
}

template<class Emit>
static void Lights(AActor* Car,float T,Emit& Spark){
 const auto X=Car->GetActorTransform();
 const float Scale=X.GetScale3D().X;
 const float Flash=FMath::Max(0.f,1.f-FMath::Min(FMath::Abs(T-.17f),FMath::Abs(T-.55f))/.13f);
 const float Thrust=FMath::SmoothStep(Launch,Launch+.23f,T);
 for(int Side:{-1,1}){
  const FVector Lamp=X.TransformPosition(FVector(-10.45,Side*3.36,-.22));
  Spark(Lamp,Scale*(1.55f+Flash*2.5f),.85f+Flash,1,0,4);
  Spark(Lamp,Scale*.46f,Flash,7,0,1);
  Spark(Lamp,Scale*1.6f,Flash,1,T*.55f,4,true);
  const FVector Rear=X.TransformPosition(FVector(10.9,Side*3.05,.62));
  Spark(Rear,Scale*1.35f,.68f,1.55f,0,5);
  if(Thrust<=0) continue;
  for(int J=0;J<24;++J){
   const float V=FMath::Frac(T*3.1f+J*.618034f);
   const float A=J*2.4f;
   const FVector P=X.TransformPosition(FVector(10+V*36*Thrust,Side*3+V*2*FMath::Sin(A),-1+V*3*FMath::Cos(A)));
   Spark(P,Scale*(1.35f-V),Thrust*(1-V),1.7f,0,J%4?1:4);
  }
 }
}
}
