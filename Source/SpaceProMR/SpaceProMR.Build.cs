using UnrealBuildTool;
public class SpaceProMR : ModuleRules {
 public SpaceProMR(ReadOnlyTargetRules Target) : base(Target) {
  PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
  PublicDependencyModuleNames.Add("EnhancedInput");
  PublicDependencyModuleNames.Add("AndroidPermission");
  if (Target.Platform == UnrealTargetPlatform.Android)
   AdditionalPropertiesForReceipt.Add("AndroidPlugin", System.IO.Path.Combine(ModuleDirectory, "ChristmasLaunch_UPL.xml"));
  PublicDependencyModuleNames.AddRange(new string[] { "ApplicationCore","Core", "CoreUObject", "Engine", "InputCore", "HeadMountedDisplay", "XRBase", "OpenXRHMD", "PICOOpenXRLoader", "PICOOpenXRMR", "PICOOpenXRHandTracking", "PICOOpenXRRuntimeSettings", "ProceduralMeshComponent", "MobileGaussianSplattingRuntime" });
 }
}


