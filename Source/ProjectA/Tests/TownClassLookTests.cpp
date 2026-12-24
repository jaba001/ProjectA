#if WITH_DEV_AUTOMATION_TESTS

#include "DataAsset/PartyDefinitionDataAsset.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Game/Run/RunEquipmentRules.h"
#include "Game/Run/RunTownEffects.h"
#include "Game/Run/RunTypes.h"
#include "ImageUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TextureResource.h"
#include "UI/Gameplay/SnapshotPortraitSession.h"
#include "Unit/PlayerUnit.h"
#include "Unit/UnitBase.h"

namespace
{
    // Photograph every town class on the portrait stage so its look can be reviewed without playing to each town.
    // 마을마다 진행하지 않고도 겉모습을 볼 수 있게 모든 전직을 초상화 무대에서 촬영합니다.
    struct FTownClassPhoto
    {
        FString Name;
        TSharedPtr<FSnapshotPortraitSession> Session;
        TWeakObjectPtr<UTextureRenderTarget2D> Targets[2];
    };

    DEFINE_LATENT_AUTOMATION_COMMAND_THREE_PARAMETER(FSaveTownClassPhotos, FAutomationTestBase*, Test, TSharedPtr<TArray<FTownClassPhoto>>, Photos, double, Started);

    bool FSaveTownClassPhotos::Update()
    {
        if (FPlatformTime::Seconds() - Started < 3.0) return false;
        for (FTownClassPhoto& Photo : *Photos) if (Photo.Session->IsStreaming()) return false;
        for (FTownClassPhoto& Photo : *Photos)
        {
            for (int32 Shot = 0; Shot < 2; ++Shot)
            {
                UTextureRenderTarget2D* Target = Photo.Targets[Shot].Get();
                TArray<FColor> Pixels;
                if (!Target || !Photo.Session->Photograph(Shot, Target)
                    || !Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels))
                {
                    Test->AddError(Photo.Name + TEXT(" 촬영 실패"));
                    continue;
                }
                for (FColor& Pixel : Pixels) Pixel.A = 255;
                TArray64<uint8> Png;
                FImageUtils::PNGCompressImageArray(Target->SizeX, Target->SizeY, Pixels, Png);
                const FString File = FPaths::ProjectSavedDir() / TEXT("Automation/TownClasses") / FString::Printf(TEXT("%s_%d.png"), *Photo.Name, Shot);
                Test->TestTrue(Photo.Name + TEXT(" 저장"), FFileHelper::SaveArrayToFile(Png, *File));
                Target->RemoveFromRoot();
            }
        }
        return true;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownClassLookTest, "ProjectA.Town.ClassLook", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTownClassLookTest::RunTest(const FString& Parameters)
{
    const UPartyDefinitionDataAsset* Party = LoadObject<UPartyDefinitionDataAsset>(nullptr, TEXT("/Game/User_JeHoon/Blueprint/DataAsset/Parties/DA_VerticalSliceParty.DA_VerticalSliceParty"));
    FProfessionDefinition Profession;
    FText Error;
    if (!TestNotNull(TEXT("파티 정의"), Party) || !TestTrue(TEXT("직업"), Party->ResolveProfession(TEXT("Warrior"), Profession, Error))) return false;
    const TSharedPtr<TArray<FTownClassPhoto>> Photos = MakeShared<TArray<FTownClassPhoto>>();
    const TCHAR* Classes[] = {TEXT(""), TEXT("Treant"), TEXT("Monk"), TEXT("Undead"), TEXT("Werewolf"), TEXT("Vampire"), TEXT("Cocoon"), TEXT("Knight"), TEXT("Assassin"), TEXT("Archmage"), TEXT("Cyborg")};
    const FName Bodies[] = {TEXT("Male"), TEXT("Female")};
    for (const TCHAR* Class : Classes)
    {
        for (const FName BodyId : Bodies)
        {
            FRunPartyMember Member;
            Member.ClassId = TEXT("Warrior");
            Member.bCreated = true;
            Member.bHasSkillLoadout = true;
            Member.CharacterId = FGuid::NewGuid();
            RunEquipmentRules::InitializeStartingEquipment(Member, RunEquipmentRules::GetStartingItemPreviews(Member.ClassId));
            const FString Tag = FString(TEXT("Town.Effect.Class.")) + Class;
            if (*Class) Member.TownGrowth.Effects.AddTag(FGameplayTag::RequestGameplayTag(FName(*Tag)));
            if (!TestTrue(TEXT("쓸 수 없는 장비 해제"), RunEquipmentRules::StowDisallowed(Member, Error))) return false;
            Member.Appearance.BodyId = BodyId;
            FTownClassPhoto& Photo = Photos->AddDefaulted_GetRef();
            Photo.Name = FString::Printf(TEXT("%s_%s"), *Class ? Class : TEXT("None"), *BodyId.ToString());
            Photo.Session = FSnapshotPortraitSession::Create(2);
            if (!TestTrue(TEXT("촬영 무대"), Photo.Session.IsValid())) return false;
            for (int32 Shot = 0; Shot < 2; ++Shot)
            {
                AUnitBase* Model = Photo.Session->PoseMember(Profession.CombatClass, Member, Error);
                if (!TestNotNull(Photo.Name + TEXT(" ") + Error.ToString(), Model)) return false;
                const RunTownEffects::FRule Rule = RunTownEffects::Combine(Member.TownGrowth.Effects);
                if (Shot == 0 && Rule.FormHP > 0.f) Model->SetTownForm(ETownForm::Beast, false);
                if (Shot == 0 && Rule.SealSeconds > 0.f) Model->SetTownForm(ETownForm::Cocoon, false);
                UTextureRenderTarget2D* Target = Photo.Session->AddModel(Shot, *Model, FIntPoint(576, 768), Shot == 0);
                Target->AddToRoot();
                Photo.Targets[Shot] = Target;
            }
            Photo.Session->BeginStreaming();
        }
    }
    ADD_LATENT_AUTOMATION_COMMAND(FSaveTownClassPhotos(this, Photos, FPlatformTime::Seconds()));
    return true;
}

#endif
