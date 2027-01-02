#include "Controller/GameplayPlayerController.h"
#include "UI/Theme/ProjectUIAudio.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/Encounter/EncounterManager.h"
#include "Game/GameModes/GameplayGameModeBase.h"
#include "Game/Town/TownBuilding.h"

ATownBuilding* AGameplayPlayerController::FindTownService(FGameplayTag TownTag, bool bInn) const
{
    for (TActorIterator<ATownBuilding> It(GetWorld()); It; ++It)
    {
        if (It->BelongsToTown(TownTag) && (bInn ? It->IsInn() : It->IsVillageChief())) return *It;
    }
    return nullptr;
}

ATownBuilding* AGameplayPlayerController::FindTownEncounterSite(FGameplayTag TownTag) const
{
    for (TActorIterator<ATownBuilding> It(GetWorld()); It; ++It)
    {
        if (It->IsEncounterSite() && It->BelongsToTown(TownTag)) return *It;
    }
    return nullptr;
}

void AGameplayPlayerController::RequestTownService(ETownService Service, int32 ExpectedBathCount)
{
    const FGameplayViewState View = GetCurrentViewState();
    const FGuid Id = GetInventoryCharacterId(View);
    if (bTownServicePending || !CanInteractInTown(View)
        || !CanChangeEquipment(View, Id)) return;
    FRunTownServiceCommand Command;
    Command.CharacterId = Id;
    Command.TownTag = View.EncounterProgress.TownTag;
    Command.Visit = RunTownServices::VisitNumber(View.CompletedNodes.Num());
    Command.Service = Service;
    Command.ExpectedBathCount = ExpectedBathCount;
    bTownServicePending = true;
    RefreshGameplayFlow();
    ServerUseTownService(Command);
}

void AGameplayPlayerController::ServerUseTownService_Implementation(const FRunTownServiceCommand& Command)
{
    const AGameplayGameModeBase* Mode = GetWorld()->GetAuthGameMode<AGameplayGameModeBase>();
    AEncounterManager* Manager = Mode ? Mode->GetEncounterManager() : nullptr;
    FRunAccountId Account;
    FText Error = FText::FromString(TEXT("지금은 마을 시설을 이용할 수 없습니다."));
    if (!Manager || IsDevelopmentLobbyBlockingRunCommands()
        || !Mode->ResolveRunParticipant(this, Account)
        || !Manager->UseTownService(Account, Command, Error))
    {
        ClientTownServiceResult(Error, true, false);
        return;
    }
    if (Command.Service == ETownService::HotSpring)
    {
        // The open panel displays each bath result without queueing a series of identical notifications.
        // 입욕 결과는 열린 화면에서 바로 갱신하고 연속 입욕 알림은 쌓지 않습니다.
        ClientTownServiceResult(FText::GetEmpty(), true, true);
        return;
    }
    if (Command.Service != ETownService::StarterKit)
    {
        ClientTownServiceResult(FText::FromString(TEXT("여관에서 회복했습니다.")), true, true);
        return;
    }

    const FText Receipt = FText::FromString(TEXT("초보자 지원 세트 수령\n흰색 장비 1인당 3개"));
    ClientTownServiceResult(Receipt, true, true);
    for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        AGameplayPlayerController* Other = Cast<AGameplayPlayerController>(It->Get());
        FRunAccountId Participant;
        if (Other && Other != this
            && Mode->ResolveRunParticipant(Other, Participant)) Other->ClientTownServiceResult(Receipt, false, true);
    }
}

void AGameplayPlayerController::RequestTownEncounter(FRunTownEncounterCommand Command)
{
    const FGameplayViewState View = GetCurrentViewState();
    Command.CharacterId = GetInventoryCharacterId(View);
    if (bTownServicePending || !CanInteractInTown(View)
        || !CanChangeEquipment(View, Command.CharacterId)) return;
    Command.RequestId = FGuid::NewGuid();
    Command.Visit = RunTownServices::VisitNumber(View.CompletedNodes.Num());
    bTownServicePending = true;
    RefreshGameplayFlow();
    ServerUseTownEncounter(Command);
}

void AGameplayPlayerController::ServerUseTownEncounter_Implementation(const FRunTownEncounterCommand& Command)
{
    const AGameplayGameModeBase* Mode = GetWorld()->GetAuthGameMode<AGameplayGameModeBase>();
    AEncounterManager* Manager = Mode ? Mode->GetEncounterManager() : nullptr;
    FRunAccountId Account;
    FText Error = FText::FromString(TEXT("지금은 마을 시설을 이용할 수 없습니다."));
    // The open screen shows the result itself, so only a refusal needs a notice.
    // 결과는 열린 화면에 표시하므로 거절된 경우에만 알림을 띄웁니다.
    const bool bUsed = Manager && !IsDevelopmentLobbyBlockingRunCommands()
        && Mode->ResolveRunParticipant(this, Account)
        && Manager->UseTownEncounter(Account, Command, Error);
    ClientTownServiceResult(bUsed ? FText::GetEmpty() : Error, true, bUsed);
}

void AGameplayPlayerController::ClientTownServiceResult_Implementation(const FText& Message, bool bRequested, bool bSucceeded)
{
    const EProjectUISound Accepted = bRequested ? EProjectUISound::Confirm : EProjectUISound::Notice;
    UProjectUIAudio::Play(this, bSucceeded ? Accepted : EProjectUISound::Error);
    if (bRequested) bTownServicePending = false;
    if (!Message.IsEmpty()) ShowBagMessage(Message);
    RefreshGameplayFlow();
}
