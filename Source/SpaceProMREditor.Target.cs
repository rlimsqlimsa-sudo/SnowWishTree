using UnrealBuildTool;
public class SpaceProMREditorTarget : TargetRules {
 public SpaceProMREditorTarget(TargetInfo Target) : base(Target) { Type=TargetType.Editor; DefaultBuildSettings=BuildSettingsVersion.V7; ExtraModuleNames.Add("SpaceProMR"); }
}

