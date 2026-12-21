// Copyright 2024 PICO Inc. All Rights Reserved.

#include "PICOOpenXRControllerInputToolset.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "BlueprintActionDatabase.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "EnhancedInputDeveloperSettings.h"
#include "Engine/Blueprint.h"
#include "Engine/Engine.h"
#include "GameFramework/Pawn.h"
#include "HeadMountedDisplayFunctionLibrary.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "K2Node_CallFunction.h"
#include "K2Node_EnhancedInputAction.h"
#include "K2Node_Event.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetStringLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/SavePackage.h"
#include "UObject/MetaData.h"

namespace
{
struct FPICOControllerKeySpec
{
	const TCHAR* KeyName;
	const TCHAR* ActionName;
};

constexpr const TCHAR* InputFolder = TEXT("/Game/PICOUnrealMCP/Input");
constexpr const TCHAR* BlueprintFolder = TEXT("/Game/PICOUnrealMCP/Blueprints");
constexpr const TCHAR* MappingContextAssetName = TEXT("IMC_PICOController_AllButtons");
constexpr const TCHAR* PawnAssetName = TEXT("BP_PICOControllerInputTestPawn");
const FName GeneratedAssetMetadataKey(TEXT("PICOUnrealMCP.GeneratedAsset"));

const FPICOControllerKeySpec PICOControllerKeySpecs[] = {
	{ TEXT("PICO_Left_X_Click"), TEXT("IA_PICO_Left_X_Click") },
	{ TEXT("PICO_Left_Y_Click"), TEXT("IA_PICO_Left_Y_Click") },
	{ TEXT("PICO_Left_X_Touch"), TEXT("IA_PICO_Left_X_Touch") },
	{ TEXT("PICO_Left_Y_Touch"), TEXT("IA_PICO_Left_Y_Touch") },
	{ TEXT("PICO_Left_Menu_Click"), TEXT("IA_PICO_Left_Menu_Click") },
	{ TEXT("PICO_Left_Grip_Click"), TEXT("IA_PICO_Left_Grip_Click") },
	{ TEXT("PICO_Left_Grip_Axis"), TEXT("IA_PICO_Left_Grip_Axis") },
	{ TEXT("PICO_Left_Trigger_Click"), TEXT("IA_PICO_Left_Trigger_Click") },
	{ TEXT("PICO_Left_Trigger_Axis"), TEXT("IA_PICO_Left_Trigger_Axis") },
	{ TEXT("PICO_Left_Trigger_Touch"), TEXT("IA_PICO_Left_Trigger_Touch") },
	{ TEXT("PICO_Left_Thumbstick_2D"), TEXT("IA_PICO_Left_Thumbstick_2D") },
	{ TEXT("PICO_Left_Thumbstick_X"), TEXT("IA_PICO_Left_Thumbstick_X") },
	{ TEXT("PICO_Left_Thumbstick_Y"), TEXT("IA_PICO_Left_Thumbstick_Y") },
	{ TEXT("PICO_Left_Thumbstick_Click"), TEXT("IA_PICO_Left_Thumbstick_Click") },
	{ TEXT("PICO_Left_Thumbstick_Touch"), TEXT("IA_PICO_Left_Thumbstick_Touch") },
	{ TEXT("PICO_Right_A_Click"), TEXT("IA_PICO_Right_A_Click") },
	{ TEXT("PICO_Right_B_Click"), TEXT("IA_PICO_Right_B_Click") },
	{ TEXT("PICO_Right_A_Touch"), TEXT("IA_PICO_Right_A_Touch") },
	{ TEXT("PICO_Right_B_Touch"), TEXT("IA_PICO_Right_B_Touch") },
	{ TEXT("PICO_Right_Grip_Click"), TEXT("IA_PICO_Right_Grip_Click") },
	{ TEXT("PICO_Right_Grip_Axis"), TEXT("IA_PICO_Right_Grip_Axis") },
	{ TEXT("PICO_Right_Trigger_Click"), TEXT("IA_PICO_Right_Trigger_Click") },
	{ TEXT("PICO_Right_Trigger_Axis"), TEXT("IA_PICO_Right_Trigger_Axis") },
	{ TEXT("PICO_Right_Trigger_Touch"), TEXT("IA_PICO_Right_Trigger_Touch") },
	{ TEXT("PICO_Right_Thumbstick_2D"), TEXT("IA_PICO_Right_Thumbstick_2D") },
	{ TEXT("PICO_Right_Thumbstick_X"), TEXT("IA_PICO_Right_Thumbstick_X") },
	{ TEXT("PICO_Right_Thumbstick_Y"), TEXT("IA_PICO_Right_Thumbstick_Y") },
	{ TEXT("PICO_Right_Thumbstick_Click"), TEXT("IA_PICO_Right_Thumbstick_Click") },
	{ TEXT("PICO_Right_Thumbstick_Touch"), TEXT("IA_PICO_Right_Thumbstick_Touch") },
};

FString ControllerInputJsonToString(const TSharedRef<FJsonObject>& Object)
{
	FString Result;
	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Result);
	FJsonSerializer::Serialize(Object, Writer);
	return Result;
}

FString LongPackageNameToAssetPath(const FString& PackageName)
{
	return FString::Printf(TEXT("%s.%s"), *PackageName, *FPackageName::GetLongPackageAssetName(PackageName));
}

FString GetInputActionPackageName(const FPICOControllerKeySpec& Spec)
{
	return FString::Printf(TEXT("%s/%s"), InputFolder, Spec.ActionName);
}

FString GetMappingContextPackageName()
{
	return FString::Printf(TEXT("%s/%s"), InputFolder, MappingContextAssetName);
}

FString GetPawnPackageName()
{
	return FString::Printf(TEXT("%s/%s"), BlueprintFolder, PawnAssetName);
}

EInputActionValueType GetActionValueTypeForKey(const FKey& Key)
{
	if (Key.IsAxis2D())
	{
		return EInputActionValueType::Axis2D;
	}

	if (Key.IsAxis1D())
	{
		return EInputActionValueType::Axis1D;
	}

	return EInputActionValueType::Boolean;
}

TSharedPtr<FJsonValue> MakeStringValue(const FString& Value)
{
	return MakeShared<FJsonValueString>(Value);
}

TSharedRef<FJsonObject> MakeAssetChangeJson(const FString& AssetPath, const FString& AssetType, bool bExists, bool bCreated, bool bUpdated, bool bSaved)
{
	const TSharedRef<FJsonObject> Change = MakeShared<FJsonObject>();
	Change->SetStringField(TEXT("assetPath"), AssetPath);
	Change->SetStringField(TEXT("assetType"), AssetType);
	Change->SetBoolField(TEXT("existedBefore"), bExists);
	Change->SetBoolField(TEXT("created"), bCreated);
	Change->SetBoolField(TEXT("updated"), bUpdated);
	Change->SetBoolField(TEXT("saved"), bSaved);
	return Change;
}

bool SaveAssetPackage(UObject* Asset)
{
	if (!Asset)
	{
		return false;
	}

	UPackage* Package = Asset->GetOutermost();
	const FString PackageFileName = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());

	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	SaveArgs.SaveFlags = SAVE_NoError;
	return UPackage::SavePackage(Package, Asset, *PackageFileName, SaveArgs);
}

bool IsToolManagedAsset(UObject* Asset)
{
	return Asset && Asset->GetPackage()->GetMetaData().GetValue(Asset, GeneratedAssetMetadataKey) == TEXT("ControllerInputTestSetup");
}

void MarkToolManagedAsset(UObject* Asset)
{
	if (Asset)
	{
		Asset->GetPackage()->GetMetaData().SetValue(Asset, GeneratedAssetMetadataKey, TEXT("ControllerInputTestSetup"));
	}
}

template <typename AssetType>
AssetType* LoadOrCreateAsset(const FString& PackageName, bool& bOutExistedBefore, bool& bOutCreated)
{
	bOutExistedBefore = false;
	bOutCreated = false;

	const FString AssetName = FPackageName::GetLongPackageAssetName(PackageName);
	const FString AssetPath = LongPackageNameToAssetPath(PackageName);

	if (AssetType* ExistingAsset = LoadObject<AssetType>(nullptr, *AssetPath))
	{
		bOutExistedBefore = true;
		return IsToolManagedAsset(ExistingAsset) ? ExistingAsset : nullptr;
	}

	UPackage* Package = CreatePackage(*PackageName);
	AssetType* Asset = NewObject<AssetType>(Package, *AssetName, RF_Public | RF_Standalone | RF_Transactional);
	FAssetRegistryModule::AssetCreated(Asset);
	MarkToolManagedAsset(Asset);
	Package->MarkPackageDirty();
	bOutCreated = true;
	return Asset;
}

UInputAction* CreateOrUpdateInputAction(const FPICOControllerKeySpec& Spec, const FKey& Key, TArray<TSharedPtr<FJsonValue>>& AssetChanges, bool& bOutSaved)
{
	bool bExistedBefore = false;
	bool bCreated = false;
	UInputAction* Action = LoadOrCreateAsset<UInputAction>(GetInputActionPackageName(Spec), bExistedBefore, bCreated);
	if (!Action)
	{
		bOutSaved = false;
		return nullptr;
	}

	const EInputActionValueType ExpectedValueType = GetActionValueTypeForKey(Key);
	const bool bUpdated = bCreated || Action->ValueType != ExpectedValueType;
	if (Action->ValueType != ExpectedValueType)
	{
		Action->Modify();
		Action->ValueType = ExpectedValueType;
		Action->MarkPackageDirty();
	}

	bOutSaved = SaveAssetPackage(Action);
	AssetChanges.Add(MakeShared<FJsonValueObject>(MakeAssetChangeJson(LongPackageNameToAssetPath(GetInputActionPackageName(Spec)), TEXT("InputAction"), bExistedBefore, bCreated, bUpdated, bOutSaved)));
	return Action;
}

UInputMappingContext* CreateOrUpdateMappingContext(const TMap<FName, UInputAction*>& ActionsByKeyName, TArray<TSharedPtr<FJsonValue>>& AssetChanges, bool& bOutSaved, int32& OutMappingCount)
{
	bool bExistedBefore = false;
	bool bCreated = false;
	UInputMappingContext* MappingContext = LoadOrCreateAsset<UInputMappingContext>(GetMappingContextPackageName(), bExistedBefore, bCreated);
	if (!MappingContext)
	{
		bOutSaved = false;
		OutMappingCount = 0;
		return nullptr;
	}

	MappingContext->Modify();
	MappingContext->UnmapAll();
	for (const FPICOControllerKeySpec& Spec : PICOControllerKeySpecs)
	{
		const FKey Key(Spec.KeyName);
		if (UInputAction* const* Action = ActionsByKeyName.Find(Key.GetFName()))
		{
			MappingContext->MapKey(*Action, Key);
		}
	}

	OutMappingCount = MappingContext->GetMappings().Num();
	MappingContext->MarkPackageDirty();
	bOutSaved = SaveAssetPackage(MappingContext);
	AssetChanges.Add(MakeShared<FJsonValueObject>(MakeAssetChangeJson(LongPackageNameToAssetPath(GetMappingContextPackageName()), TEXT("InputMappingContext"), bExistedBefore, bCreated, true, bOutSaved)));
	return MappingContext;
}

UEdGraph* GetOrCreateEventGraph(UBlueprint* Blueprint)
{
	if (!Blueprint)
	{
		return nullptr;
	}

	if (Blueprint->UbergraphPages.Num() > 0 && Blueprint->UbergraphPages[0])
	{
		return Blueprint->UbergraphPages[0];
	}

	UEdGraph* EventGraph = FBlueprintEditorUtils::CreateNewGraph(Blueprint, TEXT("EventGraph"), UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass());
	FBlueprintEditorUtils::AddUbergraphPage(Blueprint, EventGraph);
	return EventGraph;
}

UK2Node_CallFunction* AddCallFunctionNode(UEdGraph* Graph, UFunction* Function, int32 NodePosX, int32 NodePosY)
{
	if (!Graph || !Function)
	{
		return nullptr;
	}

	UK2Node_CallFunction* Node = NewObject<UK2Node_CallFunction>(Graph);
	Node->FunctionReference.SetExternalMember(Function->GetFName(), Function->GetOwnerClass());
	Node->NodePosX = NodePosX;
	Node->NodePosY = NodePosY;
	Graph->AddNode(Node, true, false);
	Node->CreateNewGuid();
	Node->PostPlacedNewNode();
	Node->AllocateDefaultPins();
	return Node;
}

UK2Node_EnhancedInputAction* AddEnhancedInputActionNode(UEdGraph* Graph, UInputAction* Action, int32 NodePosX, int32 NodePosY)
{
	if (!Graph || !Action)
	{
		return nullptr;
	}

	UK2Node_EnhancedInputAction* Node = NewObject<UK2Node_EnhancedInputAction>(Graph);
	Node->InputAction = Action;
	Node->NodePosX = NodePosX;
	Node->NodePosY = NodePosY;
	Graph->AddNode(Node, true, false);
	Node->CreateNewGuid();
	Node->PostPlacedNewNode();
	Node->AllocateDefaultPins();
	return Node;
}

void SetPinDefaultValue(UK2Node* Node, const FName PinName, const FString& Value)
{
	if (Node)
	{
		if (UEdGraphPin* Pin = Node->FindPin(PinName))
		{
			Pin->DefaultValue = Value;
		}
	}
}

void ConnectExecPins(const UEdGraphSchema_K2* Schema, UEdGraphPin* FromPin, UEdGraphPin* ToPin)
{
	if (Schema && FromPin && ToPin)
	{
		Schema->TryCreateConnection(FromPin, ToPin);
	}
}

UFunction* GetValueToStringFunction(EInputActionValueType ValueType)
{
	switch (ValueType)
	{
	case EInputActionValueType::Boolean:
		return UKismetStringLibrary::StaticClass()->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UKismetStringLibrary, Conv_BoolToString));
	case EInputActionValueType::Axis1D:
		return UKismetStringLibrary::StaticClass()->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UKismetStringLibrary, Conv_DoubleToString));
	case EInputActionValueType::Axis2D:
		return UKismetStringLibrary::StaticClass()->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UKismetStringLibrary, Conv_Vector2dToString));
	case EInputActionValueType::Axis3D:
		return UKismetStringLibrary::StaticClass()->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UKismetStringLibrary, Conv_VectorToString));
	default:
		return nullptr;
	}
}

FName GetValueToStringInputPinName(EInputActionValueType ValueType)
{
	switch (ValueType)
	{
	case EInputActionValueType::Boolean:
		return TEXT("InBool");
	case EInputActionValueType::Axis1D:
		return TEXT("InDouble");
	case EInputActionValueType::Axis2D:
		return TEXT("InVec");
	case EInputActionValueType::Axis3D:
		return TEXT("InVec");
	default:
		return NAME_None;
	}
}

void BuildPawnEventGraph(UBlueprint* Blueprint, const TArray<UInputAction*>& Actions)
{
	UEdGraph* EventGraph = GetOrCreateEventGraph(Blueprint);
	if (!EventGraph)
	{
		return;
	}

	EventGraph->Modify();
	EventGraph->Nodes.Empty();

	const UEdGraphSchema_K2* Schema = GetDefault<UEdGraphSchema_K2>();
	int32 BeginPlayNodeY = 0;
	UK2Node_Event* BeginPlayNode = FKismetEditorUtilities::AddDefaultEventNode(Blueprint, EventGraph, TEXT("ReceiveBeginPlay"), AActor::StaticClass(), BeginPlayNodeY);
	if (BeginPlayNode)
	{
		BeginPlayNode->NodePosX = 0;
		BeginPlayNode->NodePosY = 0;
	}

	UK2Node_CallFunction* SetTrackingOriginNode = AddCallFunctionNode(
		EventGraph,
		UHeadMountedDisplayFunctionLibrary::StaticClass()->FindFunctionByName(TEXT("SetTrackingOrigin")),
		320,
		0);
	SetPinDefaultValue(SetTrackingOriginNode, TEXT("Origin"), TEXT("LocalFloor"));
	ConnectExecPins(
		Schema,
		BeginPlayNode ? BeginPlayNode->FindPin(UEdGraphSchema_K2::PN_Then) : nullptr,
		SetTrackingOriginNode ? SetTrackingOriginNode->FindPin(UEdGraphSchema_K2::PN_Execute) : nullptr);

	const int32 ActionColumns = 3;
	for (int32 Index = 0; Index < Actions.Num(); ++Index)
	{
		UInputAction* Action = Actions[Index];
		const int32 Column = Index % ActionColumns;
		const int32 Row = Index / ActionColumns;
		const int32 BaseX = Column * 620;
		const int32 BaseY = 300 + Row * 180;

		UK2Node_EnhancedInputAction* ActionNode = AddEnhancedInputActionNode(EventGraph, Action, BaseX, BaseY);
		UK2Node_CallFunction* PrintNode = AddCallFunctionNode(
			EventGraph,
			UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("PrintString")),
			BaseX + 320,
			BaseY);
		UK2Node_CallFunction* ValueToStringNode = AddCallFunctionNode(
			EventGraph,
			GetValueToStringFunction(Action->ValueType),
			BaseX + 320,
			BaseY + 90);
		UK2Node_CallFunction* ConcatNode = AddCallFunctionNode(
			EventGraph,
			UKismetStringLibrary::StaticClass()->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UKismetStringLibrary, Concat_StrStr)),
			BaseX + 540,
			BaseY + 90);
		UK2Node_CallFunction* DeltaSecondsNode = AddCallFunctionNode(
			EventGraph,
			UGameplayStatics::StaticClass()->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UGameplayStatics, GetWorldDeltaSeconds)),
			BaseX + 540,
			BaseY);

		SetPinDefaultValue(ConcatNode, TEXT("A"), FString::Printf(TEXT("PICO Controller Input: %s Value="), *Action->GetName()));
		SetPinDefaultValue(PrintNode, TEXT("bPrintToScreen"), TEXT("true"));
		SetPinDefaultValue(PrintNode, TEXT("bPrintToLog"), TEXT("true"));
		SetPinDefaultValue(PrintNode, TEXT("Duration"), TEXT("0.016667"));
		SetPinDefaultValue(PrintNode, TEXT("Key"), Action->GetName());

		if (Schema && ActionNode && ValueToStringNode && ConcatNode && PrintNode)
		{
			Schema->TryCreateConnection(ActionNode->FindPin(TEXT("ActionValue")), ValueToStringNode->FindPin(GetValueToStringInputPinName(Action->ValueType)));
			Schema->TryCreateConnection(ValueToStringNode->GetReturnValuePin(), ConcatNode->FindPin(TEXT("B")));
			Schema->TryCreateConnection(ConcatNode->GetReturnValuePin(), PrintNode->FindPin(TEXT("InString")));
			if (DeltaSecondsNode)
			{
				Schema->TryCreateConnection(DeltaSecondsNode->GetReturnValuePin(), PrintNode->FindPin(TEXT("Duration")));
			}
		}
		else
		{
			SetPinDefaultValue(PrintNode, TEXT("InString"), FString::Printf(TEXT("PICO Controller Input: %s Value=<unavailable>"), *Action->GetName()));
		}

		ConnectExecPins(
			Schema,
			ActionNode ? ActionNode->FindPin(TEXT("Triggered")) : nullptr,
			PrintNode ? PrintNode->FindPin(UEdGraphSchema_K2::PN_Execute) : nullptr);
	}

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
}

UBlueprint* CreateOrUpdateTestPawn(const TArray<UInputAction*>& Actions, TArray<TSharedPtr<FJsonValue>>& AssetChanges, bool& bOutSaved)
{
	const FString PackageName = GetPawnPackageName();
	const FString AssetPath = LongPackageNameToAssetPath(PackageName);
	bool bExistedBefore = false;
	bool bCreated = false;

	UBlueprint* Blueprint = LoadObject<UBlueprint>(nullptr, *AssetPath);
	if (Blueprint)
	{
		bExistedBefore = true;
	}
	else
	{
		UPackage* Package = CreatePackage(*PackageName);
		Blueprint = FKismetEditorUtilities::CreateBlueprint(APawn::StaticClass(), Package, PawnAssetName, BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
		FAssetRegistryModule::AssetCreated(Blueprint);
		MarkToolManagedAsset(Blueprint);
		bCreated = true;
	}

	if (!Blueprint || (bExistedBefore && !IsToolManagedAsset(Blueprint)))
	{
		bOutSaved = false;
		return nullptr;
	}

	BuildPawnEventGraph(Blueprint, Actions);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);

	if (UClass* GeneratedClass = Blueprint->GeneratedClass)
	{
		if (APawn* DefaultPawn = Cast<APawn>(GeneratedClass->GetDefaultObject()))
		{
			DefaultPawn->AutoPossessPlayer = EAutoReceiveInput::Player0;
		}
	}

	Blueprint->MarkPackageDirty();
	bOutSaved = SaveAssetPackage(Blueprint);
	AssetChanges.Add(MakeShared<FJsonValueObject>(MakeAssetChangeJson(AssetPath, TEXT("Blueprint:Pawn"), bExistedBefore, bCreated, true, bOutSaved)));
	return Blueprint;
}

bool AddDefaultMappingContextConfig(UInputMappingContext* MappingContext, TSharedRef<FJsonObject> ConfigChange)
{
	static const TCHAR* EnhancedInputSettingsSection = TEXT("/Script/EnhancedInput.EnhancedInputDeveloperSettings");
	static const TCHAR* DefaultMappingContextsKey = TEXT("DefaultMappingContexts");

	UEnhancedInputDeveloperSettings* Settings = GetMutableDefault<UEnhancedInputDeveloperSettings>();
	if (!Settings || !MappingContext)
	{
		ConfigChange->SetBoolField(TEXT("success"), false);
		ConfigChange->SetStringField(TEXT("error"), TEXT("Enhanced Input developer settings or mapping context is unavailable."));
		return false;
	}

	const FString MappingContextPath = LongPackageNameToAssetPath(GetMappingContextPackageName());
	const FSoftObjectPath MappingContextSoftPath(MappingContext);
	const FString DefaultContextConfigValue = FString::Printf(
		TEXT("(InputMappingContext=\"%s\",Priority=0,bAddImmediately=True,bRegisterWithUserSettings=False)"),
		*MappingContextPath);
	bool bAlreadyPresent = false;

	for (const FDefaultContextSetting& DefaultContext : Settings->DefaultMappingContexts)
	{
		if (DefaultContext.InputMappingContext.ToSoftObjectPath() == MappingContextSoftPath)
		{
			bAlreadyPresent = true;
			break;
		}
	}

	Settings->Modify();
	const bool bEnableChanged = !Settings->bEnableDefaultMappingContexts;
	Settings->bEnableDefaultMappingContexts = true;
	if (IConsoleVariable* EnableDefaultMappingContextsCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("EnhancedInput.EnableDefaultMappingContexts")))
	{
		EnableDefaultMappingContextsCVar->Set(true, ECVF_SetByProjectSetting);
	}

	if (!bAlreadyPresent)
	{
		FDefaultContextSetting NewDefaultContext;
		NewDefaultContext.InputMappingContext = MappingContext;
		NewDefaultContext.Priority = 0;
		NewDefaultContext.bAddImmediately = true;
		NewDefaultContext.bRegisterWithUserSettings = false;
		Settings->DefaultMappingContexts.Add(NewDefaultContext);
	}

	const FString PersistentConfigFile = FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("DefaultInput.ini"));
	FConfigFile PersistentConfig;
	PersistentConfig.Read(PersistentConfigFile);
	TArray<FString> PersistentContextValues;
	PersistentConfig.GetArray(EnhancedInputSettingsSection, DefaultMappingContextsKey, PersistentContextValues);
	if (const FConfigSection* PersistentSection = PersistentConfig.FindSection(EnhancedInputSettingsSection))
	{
		PersistentSection->MultiFind(FName(TEXT("+DefaultMappingContexts")), PersistentContextValues);
	}
	const bool bConfigAlreadyPresent = PersistentContextValues.ContainsByPredicate([&MappingContextPath](const FString& Value)
	{
		return Value.Contains(MappingContextPath);
	});
	if (!bConfigAlreadyPresent)
	{
		PersistentConfig.AddToSection(
			EnhancedInputSettingsSection,
			TEXT("+DefaultMappingContexts"),
			DefaultContextConfigValue);
	}
	PersistentConfig.SetString(
		EnhancedInputSettingsSection,
		TEXT("EnhancedInput.EnableDefaultMappingContexts"),
		TEXT("True"));
	PersistentConfig.UpdateSections(*PersistentConfigFile);

	FString PersistentContents;
	const bool bPersistentWritten =
		FFileHelper::LoadFileToString(PersistentContents, *PersistentConfigFile) &&
		PersistentContents.Contains(TEXT("EnhancedInput.EnableDefaultMappingContexts=True")) &&
		PersistentContents.Contains(MappingContextPath);

	if (GConfig)
	{
		if (!bAlreadyPresent)
		{
			GConfig->AddToSection(EnhancedInputSettingsSection, DefaultMappingContextsKey, DefaultContextConfigValue, GInputIni);
		}
		GConfig->SetString(EnhancedInputSettingsSection, TEXT("EnhancedInput.EnableDefaultMappingContexts"), TEXT("True"), GInputIni);
		GConfig->Flush(false, GInputIni);
	}

	ConfigChange->SetBoolField(TEXT("success"), bPersistentWritten);
	ConfigChange->SetStringField(TEXT("configFile"), PersistentConfigFile);
	ConfigChange->SetStringField(TEXT("configSection"), EnhancedInputSettingsSection);
	ConfigChange->SetStringField(TEXT("inputMappingContext"), MappingContextPath);
	ConfigChange->SetBoolField(TEXT("alreadyPresent"), bAlreadyPresent || bConfigAlreadyPresent);
	ConfigChange->SetBoolField(TEXT("added"), !bConfigAlreadyPresent);
	ConfigChange->SetBoolField(TEXT("bEnableDefaultMappingContextsChanged"), bEnableChanged);
	ConfigChange->SetBoolField(TEXT("bAddImmediately"), true);
	ConfigChange->SetNumberField(TEXT("priority"), 0);
	if (!bPersistentWritten)
	{
		ConfigChange->SetStringField(TEXT("error"), TEXT("Failed to write persistent project DefaultInput.ini."));
	}
	return (!bConfigAlreadyPresent || bEnableChanged) && bPersistentWritten;
}

bool EnsurePICOControllerKeysRegistered(TArray<TSharedPtr<FJsonValue>>& MissingKeys)
{
	FModuleManager::Get().LoadModulePtr<IModuleInterface>(TEXT("PICOController"));

	bool bAllRegistered = true;
	for (const FPICOControllerKeySpec& Spec : PICOControllerKeySpecs)
	{
		const FKey Key(Spec.KeyName);
		if (!Key.IsValid() || !EKeys::GetKeyDetails(Key).IsValid())
		{
			bAllRegistered = false;
			MissingKeys.Add(MakeStringValue(Spec.KeyName));
		}
	}

	return bAllRegistered;
}

void AddPlannedAssets(TArray<TSharedPtr<FJsonValue>>& PlannedAssets)
{
	PlannedAssets.Add(MakeStringValue(LongPackageNameToAssetPath(GetMappingContextPackageName())));
	PlannedAssets.Add(MakeStringValue(LongPackageNameToAssetPath(GetPawnPackageName())));

	for (const FPICOControllerKeySpec& Spec : PICOControllerKeySpecs)
	{
		PlannedAssets.Add(MakeStringValue(LongPackageNameToAssetPath(GetInputActionPackageName(Spec))));
	}
}

void FindUnmanagedAssetCollisions(TArray<TSharedPtr<FJsonValue>>& OutCollisions)
{
	TArray<FString> PackageNames = { GetMappingContextPackageName(), GetPawnPackageName() };
	for (const FPICOControllerKeySpec& Spec : PICOControllerKeySpecs)
	{
		PackageNames.Add(GetInputActionPackageName(Spec));
	}

	for (const FString& PackageName : PackageNames)
	{
		const FString AssetPath = LongPackageNameToAssetPath(PackageName);
		if (UObject* ExistingAsset = LoadObject<UObject>(nullptr, *AssetPath))
		{
			if (!IsToolManagedAsset(ExistingAsset))
			{
				OutCollisions.Add(MakeStringValue(AssetPath));
			}
		}
	}
}
} // namespace

FString UPICOOpenXRControllerInputToolset::ApplyPICOControllerInputTestSetup(bool bDryRun)
{
	TArray<TSharedPtr<FJsonValue>> MissingKeys;
	const bool bPICOKeysRegistered = EnsurePICOControllerKeysRegistered(MissingKeys);

	TArray<TSharedPtr<FJsonValue>> PlannedAssets;
	AddPlannedAssets(PlannedAssets);

	TArray<TSharedPtr<FJsonValue>> AssetChanges;
	TArray<TSharedPtr<FJsonValue>> UnmanagedAssetCollisions;
	FindUnmanagedAssetCollisions(UnmanagedAssetCollisions);
	const bool bHasUnmanagedAssetCollisions = UnmanagedAssetCollisions.Num() > 0;
	TArray<TSharedPtr<FJsonValue>> Mappings;
	TArray<TSharedPtr<FJsonValue>> VerificationSteps;
	VerificationSteps.Add(MakeStringValue(TEXT("Open Project Settings > Enhanced Input and verify IMC_PICOController_AllButtons is listed under Default Mapping Contexts.")));
	VerificationSteps.Add(MakeStringValue(TEXT("Set BP_PICOControllerInputTestPawn as the default pawn or place it in a test map and possess it.")));
	VerificationSteps.Add(MakeStringValue(TEXT("Run VR Preview or deploy to a PICO device; press/touch controller inputs and confirm 'PICO Controller Input: IA_* Value=*' logs appear.")));
	VerificationSteps.Add(MakeStringValue(TEXT("Check the log does not contain 'No mapping context provided in the OpenXR Input project settings'.")));

	bool bWriteFailed = false;
	int32 MappingCount = 0;
	bool bConfigChanged = false;
	TSharedRef<FJsonObject> ConfigChange = MakeShared<FJsonObject>();
	ConfigChange->SetBoolField(TEXT("attempted"), false);

	if (!bDryRun && bPICOKeysRegistered && !bHasUnmanagedAssetCollisions)
	{
		TMap<FName, UInputAction*> ActionsByKeyName;
		TArray<UInputAction*> OrderedActions;

		for (const FPICOControllerKeySpec& Spec : PICOControllerKeySpecs)
		{
			bool bSaved = false;
			const FKey Key(Spec.KeyName);
			UInputAction* Action = CreateOrUpdateInputAction(Spec, Key, AssetChanges, bSaved);
			bWriteFailed |= !bSaved || !Action;
			if (Action)
			{
				ActionsByKeyName.Add(Key.GetFName(), Action);
				OrderedActions.Add(Action);

				const TSharedRef<FJsonObject> Mapping = MakeShared<FJsonObject>();
				Mapping->SetStringField(TEXT("key"), Spec.KeyName);
				Mapping->SetStringField(TEXT("inputAction"), LongPackageNameToAssetPath(GetInputActionPackageName(Spec)));
				Mapping->SetStringField(TEXT("valueType"), StaticEnum<EInputActionValueType>()->GetNameStringByValue(static_cast<int64>(Action->ValueType)));
				Mappings.Add(MakeShared<FJsonValueObject>(Mapping));
			}
		}

		bool bMappingContextSaved = false;
		UInputMappingContext* MappingContext = CreateOrUpdateMappingContext(ActionsByKeyName, AssetChanges, bMappingContextSaved, MappingCount);
		bWriteFailed |= !bMappingContextSaved || !MappingContext;

		bool bPawnSaved = false;
		UBlueprint* PawnBlueprint = CreateOrUpdateTestPawn(OrderedActions, AssetChanges, bPawnSaved);
		bWriteFailed |= !bPawnSaved || !PawnBlueprint;

		if (MappingContext && bMappingContextSaved && !bWriteFailed)
		{
			ConfigChange->SetBoolField(TEXT("attempted"), true);
			bConfigChanged = AddDefaultMappingContextConfig(MappingContext, ConfigChange);
			bWriteFailed |= !ConfigChange->GetBoolField(TEXT("success"));
		}
		else
		{
			ConfigChange->SetBoolField(TEXT("success"), false);
			ConfigChange->SetStringField(TEXT("error"), TEXT("DefaultInput.ini was not changed because one or more generated assets were not saved."));
		}

		FBlueprintActionDatabase::Get().RefreshAll();
	}

	const TSharedRef<FJsonObject> Summary = MakeShared<FJsonObject>();
	Summary->SetBoolField(TEXT("dryRun"), bDryRun);
	Summary->SetBoolField(TEXT("picoControllerKeysRegistered"), bPICOKeysRegistered);
	Summary->SetNumberField(TEXT("picoControllerKeyCount"), UE_ARRAY_COUNT(PICOControllerKeySpecs));
	Summary->SetNumberField(TEXT("plannedAssetCount"), PlannedAssets.Num());
	Summary->SetNumberField(TEXT("assetChangeCount"), AssetChanges.Num());
	Summary->SetNumberField(TEXT("mappingCount"), bDryRun ? UE_ARRAY_COUNT(PICOControllerKeySpecs) : MappingCount);
	Summary->SetBoolField(TEXT("configChanged"), bConfigChanged);
	Summary->SetBoolField(TEXT("writeFailed"), bWriteFailed);
	Summary->SetBoolField(TEXT("hasUnmanagedAssetCollisions"), bHasUnmanagedAssetCollisions);

	const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetNumberField(TEXT("schemaVersion"), 1);
	Result->SetStringField(TEXT("toolset"), TEXT("PICOUnrealMCP.PICOOpenXRControllerInputToolset"));
	Result->SetStringField(TEXT("tool"), TEXT("ApplyPICOControllerInputTestSetup"));
	Result->SetStringField(TEXT("status"), (!bPICOKeysRegistered || bHasUnmanagedAssetCollisions) ? TEXT("error") : (bWriteFailed ? TEXT("error") : (bDryRun ? TEXT("dryRun") : TEXT("applied"))));
	Result->SetStringField(TEXT("scope"), TEXT("PICO controller Enhanced Input smoke-test setup"));
	Result->SetBoolField(TEXT("containsWriteOperations"), !bDryRun);
	Result->SetBoolField(TEXT("requiresEditorRestart"), false);
	Result->SetBoolField(TEXT("requiresMCPReconnectAfterRestart"), false);
	const bool bRequiresXRSessionRestart = !bDryRun && GEngine && GEngine->XRSystem.IsValid();
	Result->SetBoolField(TEXT("requiresXRSessionRestart"), bRequiresXRSessionRestart);
	Result->SetStringField(TEXT("projectContentRoot"), TEXT("/Game/PICOUnrealMCP"));
	Result->SetStringField(TEXT("inputMappingContext"), LongPackageNameToAssetPath(GetMappingContextPackageName()));
	Result->SetStringField(TEXT("testPawn"), LongPackageNameToAssetPath(GetPawnPackageName()));
	Result->SetStringField(TEXT("postApplyNote"), bRequiresXRSessionRestart
		? TEXT("The current OpenXR session already exists. End VR Preview or reconnect the device/session so OpenXR rebuilds and attaches Action Sets from the new Default Mapping Context.")
		: TEXT("The IMC is registered as a Default Mapping Context before the next OpenXR session attaches Action Sets."));
	Result->SetStringField(TEXT("verificationTool"), TEXT("Run the generated pawn in VR Preview or on device; for broader project health use PICOUnrealMCP.PICOOpenXRDiagnosticToolset.GetProjectHealthCheck."));
	Result->SetObjectField(TEXT("summary"), Summary);
	Result->SetArrayField(TEXT("missingKeys"), MissingKeys);
	Result->SetArrayField(TEXT("plannedAssets"), PlannedAssets);
	Result->SetArrayField(TEXT("assetChanges"), AssetChanges);
	Result->SetArrayField(TEXT("unmanagedAssetCollisions"), UnmanagedAssetCollisions);
	Result->SetArrayField(TEXT("mappings"), Mappings);
	Result->SetObjectField(TEXT("configChange"), ConfigChange);
	Result->SetArrayField(TEXT("verificationSteps"), VerificationSteps);
	return ControllerInputJsonToString(Result);
}
