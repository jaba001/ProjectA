#include "Controller/GameplayPlayerController.h"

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

void AGameplayPlayerController::RequestTownService(ETownService Service)
{
    const FGameplayViewState View = GetCurrentViewState();
    const FGuid Id = GetInventoryCharacterId(View);
    if (bTownServicePending || !CanPickTownBuildings(View)
        || !CanChangeEquipment(View, Id)) return;
    FRunTownServiceCommand Command;
    Command.CharacterId = Id;
    Command.TownTag = View.EncounterProgress.TownTag;
    Command.Visit = RunTownServices::VisitNumber(View.CompletedNodes.Num());
    Command.Service = Service;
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
        ClientTownServiceResult(Error, true);
        return;
    }
    if (Command.Service != ETownService::StarterKit)
    {
        ClientTownServiceResult(FText::FromString(TEXT("여관에서 회복했습니다.")), true);
        return;
    }

    const FText Receipt = FText::FromString(TEXT("초보자 지원 세트 수령\n전원에게 흰색 장비 3개씩 지급했습니다."));
    ClientTownServiceResult(Receipt, true);
    for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        AGameplayPlayerController* Other = Cast<AGameplayPlayerController>(It->Get());
        FRunAccountId Participant;
        if (Other && Other != this
            && Mode->ResolveRunParticipant(Other, Participant)) Other->ClientTownServiceResult(Receipt, false);
    }
}

void AGameplayPlayerController::ClientTownServiceResult_Implementation(const FText& Message, bool bRequested)
{
    if (bRequested) bTownServicePending = false;
    ShowBagMessage(Message);
    RefreshGameplayFlow();
}
