#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Templates/UniquePtr.h"

namespace ProjectATests
{
    enum class EWorldAI : uint8
    {
        Disabled,
        Enabled
    };

    struct FTestWorldDeleter
    {
        void operator()(UWorld* World) const
        {
            if (!World) return;
            GEngine->DestroyWorldContext(World);
            World->DestroyWorld(false);
        }
    };

    // CreateWorld roots the object. The scope owns context teardown and DestroyWorld, while Unreal manages the object's memory.
    // 생성 시 루트에 등록된 월드의 컨텍스트 해제와 종료만 범위에서 담당하고, 객체 메모리는 엔진이 관리합니다.
    using FTestWorld = TUniquePtr<UWorld, FTestWorldDeleter>;

    inline FTestWorld CreateWorld(EWorldAI AI = EWorldAI::Disabled)
    {
        const UWorld::InitializationValues Values = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
            .CreateNavigation(false).CreateAISystem(AI == EWorldAI::Enabled).ShouldSimulatePhysics(false);
        FTestWorld World(UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values));
        if (World) GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World.Get());
        return World;
    }
}

#endif
