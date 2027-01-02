#include "Game/Run/RunWeaponActives.h"
#include "Game/Run/RunFirearms.h"

#include "Algo/Count.h"
#include "Combat/Round/CombatSkillVariants.h"
#include "Combat/Round/CombatStatusRules.h"
#include "DataAsset/SkillDefinitionDataAsset.h"
#include "GAS/CombatGameplayTags.h"
#include "Game/Run/EquipmentCombatRules.h"
#include "Game/Run/RunEquipmentTypes.h"
#include "Game/Run/RunSkillBalance.h"
#include "Game/Run/RunTownEffects.h"
#include "Misc/PackageName.h"
#include "ProjectA.h"
#include "Types/ProjectACsv.h"

namespace RunWeaponActivesInternal
{
    struct FAction
    {
        FGameplayTag Tag;
        FSoftObjectPath Asset;
        FText Name;
        FText Condition;
        FGameplayTagContainer Tags;
        FCombatStatusApplication Status;
        float Scale = 1.f;
        float Fixed = 0.f;
        float Range = 0.f;
        float Radius = 0.f;
        float Width = 0.f;
        float Angle = 0.f;
        int32 Minimum = 1;
        int32 Count = 1;
        int32 Pierce = 0;
        int32 Chain = 0;
        float Windup = 0.f;
        float Charge = 0.f;
        int32 MP = 0;
        int32 Ammo = 0;
        float Knockback = 0.f;
        TArray<FCombatStatusScale> StatusScales;
    };

    FGameplayTag ResolveTag(const TCHAR* Name)
    {
        return FGameplayTag::RequestGameplayTag(FName(Name), false);
    }

    bool ParseTags(const TCHAR* Input, FGameplayTagContainer& Output)
    {
        TArray<FString> Parts;
        FString(Input).ParseIntoArray(Parts, TEXT(";"), false);
        for (const FString& Part : Parts)
        {
            const FGameplayTag Tag = ResolveTag(*Part.TrimStartAndEnd());
            if (!Tag.IsValid() || Output.HasTagExact(Tag)) return false;
            Output.AddTag(Tag);
        }
        return !Output.IsEmpty();
    }

    bool ParseAction(const TArray<const TCHAR*>& Row, FAction& Action)
    {
        if (Row.Num() != 23) return false;
        Action.Tag = ResolveTag(Row[0]);
        Action.Name = FText::FromString(Row[1]);
        const FString Package = Row[2];
        const FString Path = Package + TEXT(".") + FPackageName::GetShortName(Package);
        if (!Action.Tag.MatchesTag(ResolveTag(TEXT("Skill.Active")))
            || Action.Name.IsEmpty()
            || !FPackageName::IsValidObjectPath(Path)
            || !ParseTags(Row[3], Action.Tags)) return false;
        Action.Asset = FSoftObjectPath(Path);
        Action.Condition = FText::FromString(Row[22]);
        if (!ProjectACsv::ParseDecimalFloat(Row[4], Action.Scale)
            || !ProjectACsv::ParseDecimalFloat(Row[5], Action.Fixed)
            || !ProjectACsv::ParseDecimalFloat(Row[6], Action.Range)
            || !ProjectACsv::ParseDecimalFloat(Row[7], Action.Radius)
            || !ProjectACsv::ParseDecimalFloat(Row[8], Action.Width)
            || !ProjectACsv::ParseDecimalFloat(Row[9], Action.Angle)
            || !ProjectACsv::ParseUnsignedInt(Row[10], Action.Minimum)
            || !ProjectACsv::ParseUnsignedInt(Row[11], Action.Count)
            || !ProjectACsv::ParseUnsignedInt(Row[12], Action.Pierce)
            || !ProjectACsv::ParseUnsignedInt(Row[13], Action.Chain)
            || !ProjectACsv::ParseDecimalFloat(Row[14], Action.Windup)
            || !ProjectACsv::ParseDecimalFloat(Row[15], Action.Charge)
            || !ProjectACsv::ParseUnsignedInt(Row[16], Action.MP)
            || !ProjectACsv::ParseUnsignedInt(Row[17], Action.Ammo)
            || !ProjectACsv::ParseUnsignedInt(Row[19], Action.Status.Value)
            || !ProjectACsv::ParseDecimalFloat(Row[21], Action.Knockback)) return false;
        // Only damage actions scale equipment statuses, so any other row must leave the column empty.
        // 장비 상태 수치는 피해 액티브만 곱하므로 다른 행은 이 열을 비워야 합니다.
        if (!RunWeaponActives::ParseStatusScales(Row[20], Action.Scale, Action.StatusScales)
            || (!Action.StatusScales.IsEmpty() && !Action.Tags.HasTag(ProjectACombatTags::Skill_Effect_Damage))) return false;
        if (*Row[18])
        {
            Action.Status.Status = ResolveTag(Row[18]);
            if (!CombatStatusRules::IsSupportedStatus(Action.Status.Status) || Action.Status.Value < 1) return false;
        }
        else if (Action.Status.Value != 0) return false;
        return Action.Scale > 0.f
            && Action.Scale <= 1000.f
            && Action.Fixed >= 0.f
            && Action.Fixed <= 10000.f
            && Action.Range >= 0.f
            && Action.Range <= 100.f
            && Action.Radius >= 0.f
            && Action.Radius <= 100.f
            && Action.Width >= 0.f
            && Action.Width <= 100.f
            && Action.Angle >= 0.f
            && Action.Angle <= 360.f
            && FMath::IsWithinInclusive(Action.Minimum, 1, CombatRoundRules::MaxCombatUnits)
            && FMath::IsWithinInclusive(Action.Count, 1, 5)
            && FMath::IsWithinInclusive(Action.Pierce, 0, 2)
            && FMath::IsWithinInclusive(Action.Chain, 0, 2)
            && Action.Windup >= 0.f
            && Action.Windup <= 10.f
            && Action.Charge > 0.f
            && Action.Charge <= 60.f
            && FMath::IsWithinInclusive(Action.MP, 0, 100)
            && FMath::IsWithinInclusive(Action.Ammo, 0, CombatRoundRules::MaximumAmmo)
            && Action.Knockback >= 0.f
            && Action.Knockback <= 10.f
            && (Action.Knockback == 0.f || Action.Tags.HasTag(ProjectACombatTags::Skill_Effect_Damage));
    }

    struct FCatalog
    {
        TMap<FGameplayTag, FAction> Actions;
        TMap<FName, FGameplayTagContainer> Loadouts;
        bool bLoaded = false;

        FCatalog()
        {
            bLoaded = Load();
            if (!bLoaded) UE_LOG(LogProjectA, Error, TEXT("무기 액티브 또는 무기별 액티브 목록이 잘못되었습니다."));
        }

        bool Load()
        {
            FString Source;
            if (!ProjectACsv::LoadDataCatalog(TEXT("WEAPON_ACTIVES.csv"), Source)) return false;
            const FCsvParser Parser(MoveTemp(Source));
            const auto& Rows = Parser.GetRows();
            const TCHAR* Headers[] =
            {
                TEXT("액티브 태그"), TEXT("이름"), TEXT("연출 에셋"), TEXT("효과 태그"), TEXT("위력(%)"), TEXT("고정 위력"), TEXT("거리(m)"), TEXT("반경·길이(m)"), TEXT("너비(m)"), TEXT("각도"),
                TEXT("최소 대상"), TEXT("투사체 수"), TEXT("관통"), TEXT("연쇄"), TEXT("선딜(초)"), TEXT("충전(초)"), TEXT("MP"), TEXT("탄약"), TEXT("상태 태그"), TEXT("상태 수치"), TEXT("상태 배율(%)"), TEXT("넉백(m)"), TEXT("선택 조건")
            };
            if (Rows.Num() < 2 || !ProjectACsv::HasExactHeader(Rows, Headers)) return false;
            for (int32 Index = 1; Index < Rows.Num(); ++Index)
            {
                FAction Action;
                if (!ParseAction(Rows[Index], Action) || Actions.Contains(Action.Tag))
                {
                    UE_LOG(LogProjectA, Error, TEXT("WEAPON_ACTIVES.csv %d행 오류"), Index + 1);
                    return false;
                }
                Actions.Add(Action.Tag, MoveTemp(Action));
            }
            if (!ProjectACsv::LoadDataCatalog(TEXT("WEAPON_LOADOUTS.csv"), Source)) return false;
            const FCsvParser Weapons(MoveTemp(Source));
            const auto& Table = Weapons.GetRows();
            const TCHAR* WeaponHeaders[] = {TEXT("아이템 ID"), TEXT("액티브 태그")};
            if (Table.Num() < 2 || !ProjectACsv::HasExactHeader(Table, WeaponHeaders)) return false;
            for (int32 Index = 1; Index < Table.Num(); ++Index)
            {
                if (Table[Index].Num() != 2) return false;
                const FName Id(Table[Index][0]);
                FGameplayTagContainer Grants;
                if (Id.IsNone() || Loadouts.Contains(Id)
                    || !ParseTags(Table[Index][1], Grants)) return false;
                for (const FGameplayTag& Tag : Grants) if (!Actions.Contains(Tag)) return false;
                Loadouts.Add(Id, MoveTemp(Grants));
            }
            return true;
        }
    };

    const FCatalog& GetCatalog()
    {
        static const FCatalog Catalog;
        return Catalog;
    }

    FString PreviewPower(const FAction& Action)
    {
        using namespace ProjectACombatTags;
        if (Action.Tags.HasTag(Skill_Effect_Heal)) return FString::Printf(TEXT("HP 회복 %g"), Action.Fixed);
        if (Action.Tags.HasTag(Skill_Effect_Shield)) return FString::Printf(TEXT("보호막 %g"), Action.Fixed);
        if (Action.Fixed == 0.f && Action.Tags.HasTag(ResolveTag(TEXT("Skill.Power.Shield"))))
        {
            if (Action.Tag == ResolveTag(TEXT("Skill.Active.Bell"))) return TEXT("일반 위력 = 저장한 HP");
            if (Action.Tag == ResolveTag(TEXT("Skill.Active.Charge"))) return TEXT("장비 방어도가 줄이는 일반 피해 1%당 위력 1(최소 1, 최대 60)");
            if (Action.Tag == ResolveTag(TEXT("Skill.Active.GuardHit"))) return TEXT("방패 방어도가 줄이는 일반 피해 1%당 위력 0.5(최소 1)");
            return TEXT("방패 방어도가 줄이는 일반 피해 1%당 위력 1(최소 1)");
        }
        const TCHAR* Element = TEXT("마법");
        if (Action.Tags.HasTag(Skill_Element_Physical)) Element = TEXT("일반");
        else if (Action.Tags.HasTag(Skill_Element_Fire)) Element = TEXT("화염");
        else if (Action.Tags.HasTag(Skill_Element_Cold)) Element = TEXT("냉기");
        else if (Action.Tags.HasTag(Skill_Element_Lightning)) Element = TEXT("번개");
        else if (Action.Tags.HasTag(Skill_Element_Chaos)) Element = TEXT("혼돈");
        if (Action.Fixed > 0.f) return FString::Printf(TEXT("%s 위력 %g"), Element, Action.Fixed);
        return FString::Printf(TEXT("%s 위력 %g%%"), Element, Action.Scale);
    }

    FString PreviewStatus(const FCombatStatusApplication& Application)
    {
        using namespace ProjectACombatTags;
        if (Application.Status == Status_Stunned) return TEXT("스턴");
        FCombatStatusEntry Entry;
        Entry.Status = Application.Status;
        Entry.Value = Application.Value;
        return CombatStatusRules::Summary({Entry}).ToString();
    }

    float PreviewWindup(const FAction& Action)
    {
        if (!Action.Tags.HasTag(ResolveTag(TEXT("Skill.Attack.DualStrike")))) return Action.Windup;
        // Dual strikes take their first hit timing from the animation asset, not the catalog's zero placeholder.
        // 쌍수는 목록의 0초 대신 연출 에셋에 설정된 첫 타격 시점을 사용합니다.
        const USkillDefinitionDataAsset* Definition = Cast<USkillDefinitionDataAsset>(Action.Asset.TryLoad());
        FCombatRoundSkill Art;
        FText Error;
        return Definition && Definition->ResolveRoundSkill(Art, Error) ? Art.WindupSeconds : 0.f;
    }

    RunWeaponActives::FPreview BuildPreview(const FAction& Action, const FCombatRoundSkill* Equipped = nullptr)
    {
        RunWeaponActives::FPreview Detail;
        Detail.Tag = Action.Tag;
        Detail.EffectTags = Action.Tags;
        Detail.Asset = Action.Asset;
        Detail.Name = Action.Name;
        Detail.Condition = Action.Condition;
        const bool bPerHand = Equipped && Equipped->MeleeStrikes.Num() == 2;
        TArray<FString> Values = {bPerHand ? TEXT("손마다 ") + PreviewPower(Action) : PreviewPower(Action)};
        TArray<FString> Lines;
        const auto FinishLine = [&Values, &Lines]()
        {
            if (!Values.IsEmpty()) Lines.Add(FString::Join(Values, TEXT(" · ")));
            Values.Reset();
        };
        if (Equipped)
        {
            for (const FCombatStatusApplication& Status : Equipped->StatusApplications) Values.Add(PreviewStatus(Status));
            if (!Equipped->StatusApplications.IsEmpty()) FinishLine();
        }
        else if (Action.Status.Status.IsValid()) Values.Add(PreviewStatus(Action.Status));
        // The equipped card already shows the resulting amounts; the catalog preview names only the scales that differ from the power.
        // 장착 카드는 결과 수치를 이미 보여 주므로, 목록 미리보기에서만 위력과 다른 배율을 적습니다.
        if (!Equipped)
        {
            for (const FCombatStatusScale& Scale : Action.StatusScales)
            {
                FCombatStatusEntry Entry;
                Entry.Status = Scale.Status;
                Entry.Value = FMath::RoundToInt32(Scale.Scale * Action.Scale);
                Values.Add(FString::Printf(TEXT("장비 %s%%"), *CombatStatusRules::Summary({Entry}).ToString()));
            }
        }
        if (Action.Knockback > 0.f) Values.Add(FString::Printf(TEXT("넉백 %gm"), Action.Knockback));
        if (Action.Angle > 0.f) Values.Add(FString::Printf(TEXT("전방 %gm %g°"), Action.Radius, Action.Angle));
        else if (Action.Width > 0.f) Values.Add(FString::Printf(TEXT("길이 %gm 폭 %gm"), Action.Radius, Action.Width));
        else
        {
            if (Action.Range > 0.f && !Action.Tags.HasTag(ResolveTag(TEXT("Skill.Origin.Caster")))) Values.Add(FString::Printf(TEXT("사거리 %gm"), Action.Range));
            if (Equipped && Equipped->Variant.InnerRadiusCm > 0.f) Values.Add(FString::Printf(TEXT("고리 %g~%gm"), Equipped->Variant.InnerRadiusCm * 0.01f, Action.Radius));
            else if (Action.Radius > 0.f) Values.Add(FString::Printf(TEXT("반경 %gm"), Action.Radius));
        }
        if (Equipped && Equipped->Variant.MinimumTargets != Action.Minimum) Values.Add(FString::Printf(TEXT("최소 %d명"), Equipped->Variant.MinimumTargets));
        // Keep shot counts and ammo together on the narrow equipped skill card.
        // 폭이 좁은 장착 스킬 카드에서 발사 수와 소모 탄약을 한 줄로 묶습니다.
        const bool bShowShots = Action.Count > 1 || Action.Pierce > 0
            || Action.Chain > 0;
        const bool bGroupAmmo = Equipped && Action.Ammo > 0
            && (bShowShots || Action.MP > 0);
        if (Equipped && bShowShots) FinishLine();
        if (Action.Count > 1) Values.Add(FString::Printf(TEXT("투사체 %d발"), Action.Count));
        if (bGroupAmmo) Values.Add(FString::Printf(TEXT("탄약 %d발"), Action.Ammo));
        if (Equipped && Values.Num() > 1
            && Action.Pierce > 0 && Action.Chain > 0) FinishLine();
        if (Action.Pierce > 0) Values.Add(FString::Printf(TEXT("관통 %d회"), Action.Pierce));
        if (Action.Chain > 0) Values.Add(FString::Printf(TEXT("연쇄 %d회"), Action.Chain));
        FinishLine();
        const float Windup = Equipped ? Equipped->WindupSeconds : PreviewWindup(Action);
        if (Windup > 0.f) Values.Add(FString::Printf(TEXT("선딜 %g초"), Windup));
        Values.Add(FString::Printf(TEXT("충전 %g초"), Action.Charge));
        if (Action.MP > 0) Values.Add(FString::Printf(TEXT("MP %d"), Action.MP));
        if (Action.Ammo > 0 && !bGroupAmmo) Values.Add(FString::Printf(TEXT("탄약 %d발"), Action.Ammo));
        FinishLine();
        Detail.Values = FText::FromString(FString::Join(Lines, TEXT("\n")));
        return Detail;
    }

    void SetGeometry(const FAction& Action, FCombatRoundSkill& Skill)
    {
        FCombatSkillVariant& Variant = Skill.Variant;
        Variant.PowerScale = Action.Scale / 100.f;
        Variant.LengthCm = Action.Radius * 100.f;
        Variant.WidthCm = Action.Width * 100.f;
        Variant.AngleDegrees = Action.Angle;
        Variant.MinimumTargets = Action.Minimum;
        Variant.ProjectileCount = Action.Count;
        Variant.PierceCount = Action.Pierce;
        Variant.ChainCount = Action.Chain;
        Skill.HitRange = FMath::Max(1.f, Action.Range * 100.f);
        if (Action.Tags.HasTag(ProjectACombatTags::Skill_Shape_Projectile))
        {
            Skill.Kind = ECombatRoundSkillKind::Projectile;
            Skill.Approach = ECombatRoundApproach::None;
            Skill.ProjectileLifetime = Skill.HitRange / Skill.ProjectileSpeed;
            if (Action.Tags.HasTag(ResolveTag(TEXT("Skill.Trigger.Aligned"))) || Action.Count == 2) Variant.SpreadDegrees = 0.f;
            if (Action.Tag == ResolveTag(TEXT("Skill.Active.Return")))
            {
                Skill.EffectTags.RemoveTag(ProjectACombatTags::Skill_Shape_Projectile);
                Skill.EffectTags.AddTag(ResolveTag(TEXT("Skill.Shape.Returning")));
                Skill.bTargetOnly = false;
                Variant.LengthCm = Skill.HitRange;
                Variant.bReturnOnly = true;
            }
            return;
        }
        if (Action.Tags.HasTag(ProjectACombatTags::Skill_Shape_Slash))
        {
            Variant.Shape = ResolveTag(Action.Angle > 0.f ? TEXT("Skill.Shape.Slash.Fan") : TEXT("Skill.Shape.Slash.Rectangle"));
            Skill.bTargetOnly = false;
            return;
        }
        const bool bSupport = !Action.Tags.HasTag(ProjectACombatTags::Skill_Effect_Damage);
        const bool bArea = Action.Tags.HasTag(ProjectACombatTags::Skill_Shape_Area);
        if (!bArea && !bSupport)
        {
            if (Action.Tags.HasTag(ProjectACombatTags::Skill_Shape_Chain))
            {
                Skill.Approach = ECombatRoundApproach::None;
                Skill.bUseEffectCollision = true;
                Skill.EffectOffset = FVector(Skill.HitRange * 0.5f, 0.f, 0.f);
                Skill.EffectHalfExtent.X = Skill.EffectOffset.X;
                Skill.Chain.MaxTargets = Action.Chain + 1;
                Skill.Chain.JumpDistance = 400.f;
                Skill.Chain.JumpIntervalSeconds = 0.15f;
                Skill.Chain.DamageMultiplierPerJump = 1.f;
            }
            return;
        }
        Skill.TargetRule = bSupport ? ESkillTargetRule::AllyUnit : ESkillTargetRule::EnemyUnit;
        Skill.bUseEffectCollision = true;
        Skill.bTargetOnly = bSupport;
        Skill.Kind = Action.Tags.HasTag(ResolveTag(TEXT("Skill.Origin.Caster"))) ? ECombatRoundSkillKind::Melee : ECombatRoundSkillKind::GroundAttack;
        Skill.Approach = ECombatRoundApproach::None;
        Skill.EffectOffset = FVector::ZeroVector;
        Skill.EffectHalfExtent = FVector(bArea ? Variant.LengthCm : 75.f);
        Skill.bEffectSphere = true;
        if (bArea)
        {
            Variant.Shape = ResolveTag(TEXT("Skill.Shape.Area.Circle"));
            Variant.AngleDegrees = 360.f;
            if (Action.Tag == ResolveTag(TEXT("Skill.Active.Echo"))) Variant.InnerRadiusCm = 200.f;
        }
        if (Action.Tag == ResolveTag(TEXT("Skill.Active.Spore")))
        {
            Skill.EffectDuration = 3.f;
            Variant.PulseSeconds = 1.f;
            Variant.bPersistentArea = true;
        }
    }

    bool Build(const FAction& Action, const FRunEquipmentVisual& Weapon, const TArray<FRunEquipmentVisual>& Equipment, int32 UnitId,
        bool bDualDaggers, FCombatRoundSkill& Skill, FText& Error, bool bLesson)
    {
        const bool bDualVenom = bDualDaggers && Action.Tag == ResolveTag(TEXT("Skill.Active.Venom"));
        const FAction* Animation = bDualVenom ? GetCatalog().Actions.Find(ResolveTag(TEXT("Skill.Active.Twin"))) : &Action;
        const USkillDefinitionDataAsset* Definition = Animation ? Cast<USkillDefinitionDataAsset>(Animation->Asset.TryLoad()) : nullptr;
        FCombatRoundSkill Art;
        if (!Definition || !Definition->ResolveRoundSkill(Art, Error))
        {
            Error = FText::Format(FText::FromString(TEXT("{0} 연출 에셋을 불러올 수 없습니다. {1}")), Action.Name, Error);
            return false;
        }
        // Reuse the authored visuals while preserving a separate combat identity for each action and wielder.
        // 연출은 원본 에셋에서 가져오고 판정과 식별자는 액티브 및 사용자별로 구분합니다.
        Skill.SkillId = Action.Tag.GetTagName();
        Skill.Name = Action.Name;
        Skill.Vfx = Art.Vfx;
        Skill.ImpactVfx = Art.ImpactVfx;
        Skill.CastMontage = Art.CastMontage;
        Skill.ProjectileMesh = Art.ProjectileMesh;
        Skill.ProjectileMeshTransform = Art.ProjectileMeshTransform;
        Skill.WindupSeconds = Action.Windup;
        Skill.CooldownSeconds = Action.Charge;
        Skill.MPCost = bLesson ? 0 : Action.MP;
        Skill.AmmoCost = Action.Ammo;
        Skill.EffectTags = Action.Tags;
        Skill.EffectTags.AddTag(Action.Tag);
        if (bLesson) Skill.EffectTags.AddTag(ProjectACombatTags::Skill_Town_Lesson);
        if (Action.Status.Status.IsValid()) Skill.StatusApplications.Add(Action.Status);
        Skill.EquipmentStatusScales = Action.StatusScales;
        Skill.KnockbackCm = Action.Knockback * 100.f;
        Skill.bUseEquippedWeaponDamage = Action.Tags.HasTag(ProjectACombatTags::Skill_Element_Physical) && !Action.Tags.HasTag(ResolveTag(TEXT("Skill.Power.Shield")));
        if (Skill.bUseEquippedWeaponDamage) Skill.DamageWeaponSlot = Weapon.SlotTag;
        Skill.Power = FMath::Max(1.f, Action.Fixed);
        if (Action.Tags.HasTag(ResolveTag(TEXT("Skill.Power.Shield"))) && Action.Fixed == 0.f)
        {
            const float Multiplier = Action.Tag == ResolveTag(TEXT("Skill.Active.GuardHit")) ? 50.f : 100.f;
            float Armor = Weapon.Armor;
            const bool bCharge = Action.Tag == ResolveTag(TEXT("Skill.Active.Charge"));
            if (bCharge)
            {
                Armor = 0.f;
                for (const FRunEquipmentVisual& Item : Equipment) Armor += Item.Armor;
            }
            // Shield attacks hit for the share of normal damage that the counted armor removes.
            // 방패 공격은 집계한 방어도가 줄이는 일반 피해 비율만큼의 위력을 냅니다.
            const float Rate = FMath::Min(bCharge ? 0.6f : 1.f, RunArmorRules::Rate(Armor));
            Skill.Power = FMath::Max(1.f, Rate * Multiplier);
        }
        if (Action.Tags.HasTag(ProjectACombatTags::Skill_Shape_Projectile) && Weapon.ItemTags.HasTag(ResolveTag(TEXT("Item.Weapon.Bow")))) Skill.ProjectileSpeed = 2100.f;
        SetGeometry(Action, Skill);
        if (Skill.Approach != ECombatRoundApproach::None && Art.ApproachAnimation)
        {
            Skill.ApproachAnimation = Art.ApproachAnimation;
            Skill.ApproachAnimationPlayRate = Art.ApproachAnimationPlayRate;
        }
        // Restore the caster-relative origin when reusing a slash authored around an offset collision box.
        // 앞쪽으로 옮긴 판정 상자 기준의 참격 연출을 시전자 기준으로 되돌립니다.
        if (Art.bUseEffectCollision && Art.EffectTags.HasTag(ProjectACombatTags::Skill_Shape_Slash)) Skill.Vfx.RelativeTransform.AddToTranslation(Art.EffectOffset);
        if (Skill.Chain.MaxTargets > 1 && CombatRoundRules::UsesChain(Skill))
        {
            Skill.Vfx.RelativeTransform.AddToTranslation(Art.EffectOffset - Skill.EffectOffset);
            // Reach the endpoint halfway through the flash so the beam is visible before the next jump.
            // 다음 점프로 넘어가기 전에 연결이 보이도록 점프 간격의 절반에 끝점에 도달합니다.
            if (float* Transition = Skill.Vfx.FloatParameters.Find(TEXT("User.TransitionTime"))) *Transition = Skill.Chain.JumpIntervalSeconds * 0.5f;
        }
        if (bDualVenom)
        {
            Skill.EffectTags.AddTag(ResolveTag(TEXT("Skill.Attack.DualStrike")));
            Skill.Variant.PowerScale = 0.6f;
            // Each hand applies half of the single-dagger venom, rounded up.
            // 손마다 단검 한 자루 기준 중독의 절반(올림)을 겁니다.
            if (!Skill.StatusApplications.IsEmpty()) Skill.StatusApplications[0].Value = FMath::DivideAndRoundUp(Skill.StatusApplications[0].Value, 2);
        }
        if (Skill.EffectTags.HasTag(ResolveTag(TEXT("Skill.Attack.DualStrike"))))
        {
            Skill.WindupSeconds = Art.WindupSeconds;
            Skill.MeleeStrikes = Art.MeleeStrikes;
            Skill.RequiredEquipment = Art.RequiredEquipment;
        }
        if (RunFirearms::IsFirearm(Skill.EffectTags) && !RunFirearms::Configure(Skill))
        {
            Error = FText::FromString(TEXT("총기의 탄창과 발사 수가 일치하지 않습니다."));
            return false;
        }
        CombatSkillVariants::ApplyModifiers(Skill, Equipment, UnitId);
        if (CombatRoundRules::IsValidSkill(Skill)) return true;
        Error = FText::Format(FText::FromString(TEXT("{0} 액티브 판정 수치가 올바르지 않습니다.")), Action.Name);
        return false;
    }
}

bool RunWeaponActives::AppendTags(FName ItemId, FGameplayTagContainer& Tags)
{
    const auto& Catalog = RunWeaponActivesInternal::GetCatalog();
    if (!Catalog.bLoaded) return false;
    if (const FGameplayTagContainer* ActionTags = Catalog.Loadouts.Find(ItemId)) Tags.AppendTags(*ActionTags);
    return true;
}

float RunWeaponActives::GetChargeSeconds(FGameplayTag Tag, float DefaultSeconds)
{
    const auto& Catalog = RunWeaponActivesInternal::GetCatalog();
    const auto* Action = Catalog.bLoaded ? Catalog.Actions.Find(Tag) : nullptr;
    return Action ? Action->Charge : DefaultSeconds;
}

void RunWeaponActives::CollectPresentationAssets(const FGameplayTagContainer& Tags, TArray<FSoftObjectPath>& Assets)
{
    using namespace RunWeaponActivesInternal;
    const FCatalog& Catalog = GetCatalog();
    for (const FGameplayTag& Tag : Tags)
    {
        if (const FAction* Action = Catalog.Actions.Find(Tag)) Assets.AddUnique(Action->Asset);
    }
}

TArray<RunWeaponActives::FPreview> RunWeaponActives::Preview(const FGameplayTagContainer& Tags)
{
    using namespace RunWeaponActivesInternal;
    TArray<FPreview> Result;
    for (const FGameplayTag& Tag : Tags)
    {
        if (const FAction* Action = GetCatalog().Actions.Find(Tag)) Result.Add(BuildPreview(*Action));
    }
    return Result;
}

bool RunWeaponActives::ParseStatusScales(const TCHAR* Input, float PowerPercent, TArray<FCombatStatusScale>& Scales)
{
    using namespace ProjectACombatTags;
    if (!Input || !*Input) return true;
    if (PowerPercent <= 0.f) return false;
    TArray<FString> Parts;
    FString(Input).ParseIntoArray(Parts, TEXT(";"), false);
    for (const FString& Part : Parts)
    {
        FString Name, Number;
        float Percent = 0.f;
        if (!Part.Split(TEXT("="), &Name, &Number) || !ProjectACsv::ParseDecimalFloat(Number.TrimStartAndEnd(), Percent)) return false;
        FCombatStatusScale Scale;
        Scale.Status = RunWeaponActivesInternal::ResolveTag(*Name.TrimStartAndEnd());
        Scale.Scale = Percent / PowerPercent;
        const bool bNarrow = Scale.Status == Status_Poisoned || Scale.Status == Status_Bleeding;
        if (!CombatStatusRules::EquipmentStatuses().Contains(Scale.Status)
            || Scales.ContainsByPredicate([&Scale](const FCombatStatusScale& Other) { return Other.Status == Scale.Status; })
            || Percent < 0.f
            || Percent > 1000.f
            || Scale.Scale > 100.f
            || (bNarrow && Percent != 0.f && (Percent < 50.f || Percent > 150.f))) return false;
        Scales.Add(Scale);
    }
    return true;
}

RunWeaponActives::FPreview RunWeaponActives::PreviewEquipped(const FCombatRoundSkill& Skill, const TArray<FRunEquipmentVisual>* Equipment)
{
    using namespace RunWeaponActivesInternal;
    const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(Skill.SkillId, false);
    const FAction* Base = GetCatalog().Actions.Find(Tag);
    if (!Base || !Skill.Variant.OriginalTags.HasTagExact(Tag)) return {};

    // Read the resolved combat values without applying the equipment a second time.
    // 장비 보정을 다시 계산하지 않고 실제 전투에 쓰는 수치를 읽습니다.
    FAction Action = *Base;
    const FCombatSkillVariant& Variant = Skill.Variant;
    Action.Tags = Skill.EffectTags;
    Action.Scale = Variant.PowerScale * 100.f;
    if (Action.Tags.HasTag(ResolveTag(TEXT("Skill.Power.Shield"))) && Tag != ResolveTag(TEXT("Skill.Active.Bell"))) Action.Fixed = Skill.Power * Variant.PowerScale;
    Action.Range = Skill.HitRange > 1.f ? Skill.HitRange * 0.01f : 0.f;
    Action.Count = Variant.ProjectileCount + static_cast<int32>(Variant.bRepeatShot);
    Action.Pierce = Variant.PierceCount;
    Action.Chain = Variant.ChainCount;
    Action.Charge = Skill.CooldownSeconds;
    Action.MP = Skill.MPCost;
    Action.Ammo = Skill.AmmoCost;
    Action.Knockback = Skill.KnockbackCm * 0.01f;
    const FCombatSkillFootprint Footprint = FCombatSkillFootprint::FromSkill(Skill);
    const bool bArea = Footprint.IsValid();
    Action.Angle = Footprint.AngleDegrees < 360.f ? Footprint.AngleDegrees : 0.f;
    Action.Radius = bArea ? Variant.LengthCm * 0.01f : 0.f;
    Action.Width = bArea && Footprint.AngleDegrees == 0.f ? Variant.WidthCm * 0.01f : 0.f;
    if (Action.Radius > 0.f && Skill.Kind == ECombatRoundSkillKind::Melee) Action.Range = 0.f;
    if (Variant.bReturnOnly) Action.Range = Variant.LengthCm * 0.01f;

    const bool bPerHand = Skill.MeleeStrikes.Num() == 2;
    if (Tag == ResolveTag(TEXT("Skill.Active.Venom"))) Action.Condition = FText::FromString(bPerHand ? TEXT("양손으로 한 번씩 찔러 중독 부여") : TEXT("한 번 찔러 중독 부여"));
    else if (Variant.MinimumTargets != Base->Minimum || Action.Angle != Base->Angle
        || Action.Count != Base->Count || bArea != Base->Tags.HasTag(ProjectACombatTags::Skill_Shape_Area)
        || (Skill.Kind == ECombatRoundSkillKind::Projectile) != Base->Tags.HasTag(ProjectACombatTags::Skill_Shape_Projectile)
        || (!bPerHand && Base->Tags.HasTag(ResolveTag(TEXT("Skill.Attack.DualStrike")))))
    {
        Action.Condition = FText::Format(FText::FromString(TEXT("기본 효과 · {0}")), Base->Condition);
    }
    if (!Equipment || Action.Tags.HasTag(ProjectACombatTags::Skill_Effect_Heal) || Action.Tags.HasTag(ProjectACombatTags::Skill_Effect_Shield)) return BuildPreview(Action, &Skill);

    // Combat adds these on a target's first contact in a cast, so a dual strike shows the amounts of its first blade.
    // 전투는 한 시전에서 대상을 처음 맞힐 때 이 수치를 더하므로, 쌍수 타격은 첫 칼날의 수치를 보여 줍니다.
    FCombatRoundSkill Shown = Skill;
    if (bPerHand) Shown.DamageWeaponSlot = Skill.MeleeStrikes[0].WeaponSlot;
    EquipmentCombatRules::AddStatusPower(*Equipment, Shown);
    return BuildPreview(Action, &Shown);
}

bool RunWeaponActives::Append(const TArray<FRunEquipmentVisual>& Equipment, FCombatRoundUnitView& Entry, TArray<FCombatRoundSkill>& Skills, TSet<FSoftObjectPath>& Replaced,
    FText& Error, const FGameplayTagContainer& TownEffects)
{
    using namespace RunWeaponActivesInternal;
    const FCatalog& Catalog = GetCatalog();
    if (!Catalog.bLoaded)
    {
        Error = FText::FromString(TEXT("무기 액티브 목록을 불러오지 못했습니다."));
        return false;
    }
    const FGameplayTag Lesson = RunTownEffects::Lesson(TownEffects);
    const FAction* Learned = Catalog.Actions.Find(Lesson);
    if (Lesson.IsValid()
        && (!Learned || !Learned->Tags.HasTag(ProjectACombatTags::Skill_Attack_Magic)
            || Learned->Ammo != 0))
    {
        Error = FText::FromString(TEXT("마법학교에서 배운 주문 정보를 확인할 수 없습니다."));
        return false;
    }
    const SIZE_T WeaponCount = Algo::CountIf(Equipment, [](const FRunEquipmentVisual& Item) { return EquipmentCombatRules::IsDamageWeapon(Item.ItemTags); });
    const FGameplayTag Dagger = ResolveTag(TEXT("Item.Weapon.Dagger"));
    const SIZE_T DaggerCount = Algo::CountIf(Equipment, [Dagger](const FRunEquipmentVisual& Item) { return Item.ItemTags.HasTag(Dagger); });
    for (const FRunEquipmentVisual& Weapon : Equipment)
    {
        if (Weapon.ItemTags.HasTagExact(ResolveTag(TEXT("Skill.Active.Unpick")))) Entry.SeamSlots.AddTag(Weapon.SlotTag);
        bool bManaged = false;
        for (const FGameplayTag& Tag : Weapon.ItemTags)
        {
            const FAction* Action = Catalog.Actions.Find(Tag);
            if (!Action) continue;
            bManaged = true;
            if (Entry.SkillIds.Contains(Tag.GetTagName())) continue;
            if (Action->Tags.HasTag(ResolveTag(TEXT("Skill.Trigger.ShieldOnly"))) && WeaponCount > 0) continue;
            if (Action->Tags.HasTag(ResolveTag(TEXT("Skill.Trigger.Dual"))) && DaggerCount != 2) continue;
            if (Action->Tags.HasTag(ResolveTag(TEXT("Skill.Trigger.SingleHand"))) && DaggerCount != 1) continue;
            FCombatRoundSkill Skill;
            if (!Build(*Action, Weapon, Equipment, Entry.UnitId, DaggerCount == 2, Skill, Error, Tag == Lesson)) return false;
            Entry.SkillIds.Add(Skill.SkillId);
            Skills.Add(MoveTemp(Skill));
        }
        if (!bManaged) continue;
        for (const FSoftObjectPath& Path : Weapon.WeaponSkillAssets) Replaced.Add(Path);
        for (const FSoftObjectPath& Path : EquipmentCombatRules::GetIntrinsicSkills(Weapon.ItemTags)) Replaced.Add(Path);
    }
    if (Learned && !Entry.SkillIds.Contains(Lesson.GetTagName()))
    {
        FCombatRoundSkill Skill;
        if (!Build(*Learned, FRunEquipmentVisual(), Equipment, Entry.UnitId, false, Skill, Error, true)) return false;
        Entry.SkillIds.Add(Skill.SkillId);
        Skills.Add(MoveTemp(Skill));
    }
    const FGameplayTag Soul = RunTownEffects::Soul(TownEffects);
    if (Soul.IsValid() && !Entry.SkillIds.Contains(Soul.GetTagName()))
    {
        const FAction* Action = Catalog.Actions.Find(Soul);
        if (!Action || !Action->Tags.HasTag(ProjectACombatTags::Skill_Effect_Damage)) return false;
        FCombatRoundSkill Skill;
        if (!Build(*Action, FRunEquipmentVisual(), Equipment, Entry.UnitId, false, Skill, Error, false)) return false;
        Skill.AmmoCost = 0;
        Entry.SkillIds.Add(Skill.SkillId);
        Skills.Add(MoveTemp(Skill));
    }
    const RunTownEffects::FRule* Teaching = RunTownEffects::Teaching(TownEffects);
    if (!Teaching) return true;
    FCombatRoundSkill Prayer;
    if (Teaching->TeachingActive.IsValid())
    {
        const FAction* Action = Catalog.Actions.Find(Teaching->TeachingActive);
        if (!Action || !Action->Tags.HasTag(ProjectACombatTags::Skill_Effect_Heal)) return false;
        if (!Build(*Action, FRunEquipmentVisual(), Equipment, Entry.UnitId, false, Prayer, Error, false)) return false;
    }
    else
    {
        const USkillDefinitionDataAsset* Definition = Cast<USkillDefinitionDataAsset>(Teaching->TeachingAsset.TryLoad());
        if (!Definition || !Definition->ResolveRoundSkill(Prayer, Error)) return false;
        if (!RunSkillBalance::ApplyCatalogSkill(Definition->GetPrimaryAssetId(), Prayer, Error)) return false;
        Prayer.CooldownSeconds = Teaching->TeachingCooldown;
        CombatSkillVariants::Resolve(Prayer, Teaching->TeachingAsset, Equipment, Entry.UnitId);
    }
    if (!Prayer.EffectTags.HasTag(ProjectACombatTags::Skill_Effect_Heal)) return false;
    // One shared action keeps the weapon's normal mana cost once the free casts are spent.
    // 무료 횟수를 다 쓰면 같은 행동을 무기의 원래 MP 비용으로 사용합니다.
    for (FCombatRoundSkill& Equipped : Skills)
    {
        if (Equipped.SkillId != Prayer.SkillId || Equipped.Variant.UnitId != Entry.UnitId) continue;
        Equipped.EffectTags.AddTag(ProjectACombatTags::Skill_Town_Teaching);
        return true;
    }
    Prayer.EffectTags.AddTag(ProjectACombatTags::Skill_Town_Teaching);
    Prayer.EffectTags.AddTag(ProjectACombatTags::Skill_Town_TeachingOnly);
    Prayer.Variant.UnitId = Entry.UnitId;
    Prayer.MPCost = 0;
    Entry.SkillIds.Add(Prayer.SkillId);
    Skills.Add(MoveTemp(Prayer));
    return true;
}
