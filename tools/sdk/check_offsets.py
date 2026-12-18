#!/usr/bin/env python3
"""Compare HK/SDK/RobRunSDK.h against a cached HyperSDK dump.

Read-only: it never rewrites the header. It resolves every header namespace to a
dump class (member-overlap score plus namespace votes from the TypeInfo globals)
and reports each constant as one of

    OK            offset unchanged
    MOVED 0x.. -> 0x..   field exists at a different offset
    GONE          field no longer declared on the class
    AMBIGUOUS     class name exists several times and the evidence is too thin
    NO-CLASS      namespace not present in the dump at all
    ALIAS         header constant defined as another constant

Default scope is what the code actually consumes (`rr::Ns::Name` in HK/**),
`--all` covers the whole header, `--emit Ns` prints a ready-to-paste block of
normalized identifiers for one class.

Usage:
    python tools/sdk/fetch_dump.py
    python tools/sdk/check_offsets.py            # consumed constants, exit 1 on drift
    python tools/sdk/check_offsets.py --all
    python tools/sdk/check_offsets.py --emit WorldEntitiesModel
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HEADER = ROOT / "HK" / "SDK" / "RobRunSDK.h"
CACHE = Path(__file__).resolve().parent / "cache"
CONST_RE = re.compile(r"inline constexpr std::uintptr_t\s+(\w+)\s*=\s*([^;]+);")
NS_RE = re.compile(r"^\s*namespace\s+(\w+)\s*\{")

# Namespaces that are engine/native layout or pure bookkeeping, not dump classes.
SKIP_NS = {
    "Object", "Klass", "FieldInfo", "Il2CppType", "Il2CppString", "Array", "List",
    "Dict", "HashSet", "PackedSlot", "Read", "UpdaterChain", "ClassTable",
    "ClassIndex", "AccessorRva", "CameraState", "UnityPlayerRva", "InventoryRva",
}

# Header namespace -> dump class, when the namespace is not the class name.
NS_CLASS = {
    "BattleCameraModelOffsets": "BattleCameraModel",
    "PlayerClient": "PlayerClientModel",
    "FakeSpreadModel": "PlayerFakeSpreadModel",
    "StaminaModel": "BattleCharacterStaminaModel",
    "TextLabelT": "TextLabel<T1>",
    "CommonModel": "BattleCharacterCommonData",
    "DescriptionModelT": "DescriptionModel<T>",
    "PrimitiveData": "PrimitiveData<T>",
    "IdentifiedBase": "Identified",
    "DoorModelOffset": "DoorModel",
    "DoorStateModelOffset": "DoorStateModel",
    "LootObjectItemDescriptionModel": "LootObjectItemDescription",
    "InventoryItemDescriptionModel": "InventoryItemDescription",
    "InventoryItemSellPriceModifierModel": "InventoryItemSellPriceModifier",
    "LocationLootNodeDescriptionModel": "LocationLootNodeDescription",
    "LocationContainerDescriptionModel": "LocationContainerDescription",
    "LocationFurnitureDescription": "FurnitureLootDescription",
    "LocationCargoWorkbench": "LocationCargoOpenWorkbenchDescription",
    "LocationStaticCargoDescriptionModel": "LocationStaticCargoDescription",
    "CargoDescriptionModel": "CargoDescription",
    "BuildingCargoModel": "IBuildingCargoModel",
    "InventoryItemModel": "IInventoryItemModel",
    "InventoryStackModel": "IInventoryStackModel",
    "InventoryIntentionModel": "InventoryIntention",
    "DropEntityModel": "CargoEntityModel",
    "DropClientModel": "ClientDropCargoModel",
    "LootDialogUpdaters": "LootDialogUpdater",
    "UiScrollRect": "ScrollRect",
    "PartyModel": "Models.Models.Party.PartyModel",
    "CharacterSlotsRoot": "ClientCharacterSlotsModel",
    "CharacterSlotsModel": "ClientCharacterSlotsModel",
    "LookDirectionInput": "LookDirectionInputModel",
    "ReplicatedTransformModel": "CharacterReplicatedTransformModel",
    "AnimationView": "CharacterAnimationView",
    "WithWeaponView": "CharacterWeaponView",
}

# Header constant -> dump class, for namespaces that mix several classes.
KEY_CLASS = {
    "Cinemachine::BrainCameraState": "CinemachineBrain",
    "Cinemachine::BrainFov": "CinemachineBrain",
    "Cinemachine::BrainActiveCameraPrev": "CinemachineBrain",
}
# changing the shape. Only add an entry when the dump shows the successor.
ALIASES = {
    "BattleCharacterModel::CharacterTransformModel": "Transform",
    "BattleCharacterModel::NicknameModel": "Nickname",
    "BattleCharacterModel::SkeletonAnimation": "SkeletonAnimationModel",
    "BattleCharacterModel::Skeleton": "SkeletonModel",
    "BattleCharacterModel::ItemInHands": "ItemInHandsModel",
    "BattleCharacterModel::InVehicle": "InVehicleModel",
    "BattleCharacterModel::State": "StateModel",
    "BattleCharacterModel::PlayerRole": "Role",
    "BattleCharacterModel::RobberInventoryCost": "RobberInventoryCostModel",
    "BattleCharacterModel::Pbm": "PlayerBattleModel",
    "BattleCharacterModel::Knockout": "KnockoutModel",
    "BattleCharacterModel::Knockdown": "KnockdownModel",
    "BattleCharacterModel::KnockdownLeaveState": "KnockdownLeaveStateModel",
    "BattleCharacterModel::CharacterSpeed": "CharacterSpeedModel",
    "BattleCharacterModel::Crouch": "CrouchModel",
    "BattleCharacterModel::IsSprinting": "IsSprintingModel",
    "BattleCharacterModel::ChangeRoleTickIndex": "ChangeRoleTickIndexModel",
    "BattleCharacterModel::IsDeadWrapper": "IsDead",
    "BattleModel::ActiveUpdaters": "_updaters",
    "Game::ActiveUpdaters": "_updaters",
    "BattleEntitiesModel::EntityDict": "_models",
    "BattleEntitiesModel::CharacterSlotsRoot": "_characterSlotModel",
    "BattleEntitiesModel::LocalPlayerEntityModel": "Player",
    "PlayerEntityModel::Client": "ClientModel",
    "PlayerEntityModel::Server": "ServerModel",
    "RealmInfoModel::Data": "RealmInfoData",
    "OwnedSettlementData::SettlementName": "Settlement",
    "BattleData::Common": "CitizensRoleData",
    "CharacterTransformModel::Position": "X",
    "CharacterClientModel::FireModel": "CharacterFireModel",
    "RecoilModel::OffsetVec": "RecoilOffset",
    "BattleSettingsDescription::Id": "IdentifiedBase",
    "KnockoutModel::DescriptionId": "EndTs",
    "KnockoutModel::Phase": "knockoutPhase",
    "CollectionTableModel::Position": "InitializeModel",
    "CollectionTableModel::Orientation": "DestroyModel",
    "MoneyWorkbenchModel::Position": "DescriptionModel",
    "MoneyWorkbenchModel::Orientation": "DestroyModel",
    "MoneyWorkbenchModel::DescValue": "_data",
    "PocketsModel::Models": "_beltItemModel",
    "PocketsModel::ItemModel": "_startPocketsCount",
    "PocketsModel::StackModel": "Slots",
    "InitArmorModel::HasArmor": "_hasArmorData",
    "InventoryCellsSizeDescription::Columns": "LineLength",
    "InventoryCellsSizeDescription::MaximumLines": "LinesCount",
    "CharacterInventoryModel::CellsSize": "Description",
    "CharacterInventoryModel::Backpack": "_backpackSlotModel",
    "CharacterInventoryModel::BaseLines": "_startLinesCount",
    "Parties::PartiesById": "_parties",
    "PlayerRotationInputModel::RotationQuat": "Rotation",
    "CharacterSlotsRoot::SlotDict": "_slotByEntityId",
    "CharacterSlotsModel::SlotDict": "_slotByEntityId",
    "CharacterSlotsModel::SlotDictLegacy": "_slotByPublicId",
    "BattleCharacterEntityModel::BattleCharacterModel": "ClientModel",
    "BattleCharacterPrivateModel::CheatReduceIncomeDamage": "CheatReduceIncomeDamageToOneEnabled",
    "BattleCharacterPrivateModel::CheatReduceIncomeDetention": "CheatReduceIncomeDetentionPointsToOneEnabled",
    "KnockoutModel::PhaseDescription": "_knockoutPhase",
    "ReplicatedTransformModel::PositionPrimitive": "_position",
    "ReplicatedTransformModel::OrientationPrimitive": "_rx",
    "SkeletonConfig::LocalPosOriOff": "BoneDataLocalPositionOrientationOffset",
    "SkeletonConfig::ModelOriOff": "BoneDataModelOrientationOffset",
    "SkeletonConfig::LengthOff": "BoneDataLengthOffset",
    "SkeletonConfig::HierarchyData": "BonesHierarchyData",
    "SkeletonModel::Description": "_skeletonDescription",
    "AnimationView::HeadView": "HeadManualControlView",
    "AnimationView::TorsoView": "CharacterTorsoDeformationView",
    "BattleCameraModelOffsets::Distance": "DistanceToFollowTarget",
    "BattleCameraModelOffsets::BlockEnd": "DistanceToFollowTarget",
    "Cinemachine::BrainCameraState": "m_CameraState",
    "InventoryItemDescription::EnumItemIndex": "Index",
    "InventoryItemDescription::CellWidth": "CellsSize",
    "InventoryItemDescription::CellHeight": "CellsSize",
    "IdentifiedBase::Index": "Index",
    "BattleUpdater::CinematicUpdater": "_battleCinematicUpdater",
    "BattleCameraModelOffsets::LookQuat": "LookAtCameraOrientation",
    "WorldEntitiesModel::LootsInstance": "_loots",
    "WorldEntitiesModel::VehicleLootsInstance": "_vehicleLoots",
    "WorldEntitiesModel::CargosInstance": "_cargos",
    "WorldEntitiesModel::SafeDoorsRO": "_safeDoors",
    "WorldEntitiesModel::CryptoWorkbenchesRO": "_cryptoWorkbenchPublicModels",
    "BattleCharacterEntityView::NativeObject": "m_CachedPtr",
    "BattleCharacterEntityView::WithWeaponView": "WithWeaponAnimationView",
    "VehicleModel::Description": "VehicleType",
    "CollectionTableModel::DescValue": "DescriptionModel",
    "CollectionTableModel::DescriptionPosition": "InitializeModel",
    "MoneyWorkbenchModel::DescriptionPosition": "DescriptionModel",
    "SettlementCashModel::EntityId": "_data",
    "SettlementCashModel::ConquestEntityId": "Description",
    "CashLootNodeModel::Position": "_cashAmountData",
    "CashLootNodeModel::DescriptionPosition": "Description",
    "SecurityAlarmModel::DescEntityId": "Description",
    "SecurityPanelModel::DescPos": "Description",
    "AccessEntityModel::AccessGranted": "Description",
    "LocationDoorModel::DescWorldPos": "Description",
    "PlotContainerModel::DescriptionPosition": "InteractIgnoreRigidBodies",
    "StorageBoxModel::DescriptionPosition": "InitializeModel",
    "ShelvingModel::DescriptionPosition": "CargoInventoryModel",
    "LootNodeModel::DescriptionPosition": "StepsModel",
    "SafeDoorModel::DescriptionPosition": "_isWaitingForTransition",
    "ProlongedInteractionModel::DataValue": "_endTs",
    "InventoryIntentionModel::Now": "_cachedItemActionModel",
    "InventoryIntentionModel::TimeMs": "_cachedItemActionModel",
    "ClientDropCargoModel::DataState": "DropCargoModel",
    "DropClientModel::Position": "DropCargoModel",
    "CoinsByDataModel::Value": "_coinsData",
    "EquipSlotsModel::Models": "_models",
    "StaminaModel::ConfigWaste": "_directionChangeTs",
    "LootDialogUpdaters::ContainerBattleModel": "_inventoryDialogModel",
    "InventoryCellsRevealSlotUpdater::ShineDurationHasValue": "_shineDuration",
    "InventoryCellsRevealSlotUpdater::ShineDurationValue": "_shineDuration",
    "InventoryCellsRevealSlotUpdater::IconRevealDurationHasValue": "_iconRevealDuration",
    "InventoryCellsRevealSlotUpdater::IconRevealDurationValue": "_iconRevealDuration",
    "UiScrollRect::Viewport": "m_Viewport",
    "InventoryRevealViewDescriptions::Stride": "_list",
    "InventoryRevealViewDescriptions::PairDesc": "_dictionary",
    "InventoryRevealViewDescriptions::ShineView": "RevealShineFxMaterial",
    "InventoryRevealViewDescriptions::ShineDuration": "TimeToOneCellBorder",
    "InventoryRevealViewDescriptions::IconView": "RevealIconFxMaterial",
    "InventoryRevealViewDescriptions::IconDuration": "TimeToOneCellBorder",
    "StaminaModel::Amount": "_directionChangeAmount",
    "ScreensUpdater::EntryUpdater": "_model",
    "ScreensUpdater::EntryStride": "_endGameModel",
    "InventoryCellsRevealView::RectTransform": "_selfRectTransform",
    "LocationDoorModel::UnlockStateValue": "UnlockState",
    "LocationDoorModel::InnerDoorModel": "DoorModel",
    "OutbuildingModel::CargoProductionWorkbenches": "CargoProductionWorkbenchModels",
    "CargoChargeWorkbenchModel::LocationDescription": "LocationCargoChargeWorkbenchDescription",
    "CargoInventorySlotModel::CargoData": "_cargo",
    "StaticLootObjectDescription::LootItemFunc": "LootObjectItemDescriptionFunc",
    "SetMovementModel::Position": "X",
    "CoinsByDataModel::Data": "_coinsData",
    "PartyModel::Entities": "Entities",
    "DropClientModel::DataState": "DataState",
    "DescriptionModelT::Value": "Value",
    "LocationCargoWorkbench::ModelEntityId": "Description",
    "InventoryItemDescriptionModel::WeaponFunc": "WeaponFunc",
    "InventoryItemSellPriceModifierModel::Modifier": "Modifier",
    "BattleCharacterSlotData::wrapper_value": "_items",
    "WorldEntitiesModel::NotSpawnedBattleCharacters": "_notSpawnedBattleCharacters",
    "WorldEntitiesModel::BattleCharacters": "_battleCharacters",
    "WorldEntitiesModel::Containers": "_containers",
    "WorldEntitiesModel::AccessEntities": "_accessEntities",
    "WorldEntitiesModel::SecurityAlarms": "_securityAlarms",
    "WorldEntitiesModel::Loots": "_loots",
    "WorldEntitiesModel::VehicleLoots": "_vehicleLoots",
    "WorldEntitiesModel::Doors": "_doors",
    "WorldEntitiesModel::UnlockEntities": "_unlockEntities",
    "WorldEntitiesModel::BreachEntities": "_breachEntities",
    "WorldEntitiesModel::MetalDetectors": "_metalDetectors",
    "WorldEntitiesModel::StaticLootObjects": "_staticLootObjects",
    "WorldEntitiesModel::RandomLootObjects": "_randomLootObjects",
    "WorldEntitiesModel::InteractEntities": "_interactEntities",
    "WorldEntitiesModel::LootNodes": "_lootNodes",
    "WorldEntitiesModel::SecurityPanels": "_securityPanels",
    "WorldEntitiesModel::VehicleTrunks": "_vehicleTrunks",
    "WorldEntitiesModel::Cargos": "_cargos",
    "WorldEntitiesModel::CollectionTables": "_collections",
    "WorldEntitiesModel::CargoOpenWorkbenches": "_cargoOpenWorkbenches",
    "WorldEntitiesModel::CargoExchangeWorkbenches": "_cargoExchangeWorkbenches",
    "WorldEntitiesModel::BuildingCargos": "_buildingCargos",
    "WorldEntitiesModel::SafeDoors": "_safeDoors",
    "WorldEntitiesModel::StorageBoxes": "_storages",
    "WorldEntitiesModel::PlotContainers": "_plotContainers",
    "WorldEntitiesModel::Shelvings": "_shelvings",
    "WorldEntitiesModel::MoneyWorkbenches": "_moneyWorkbenches",
    "WorldEntitiesModel::Buildings": "_buildings",
    "WorldEntitiesModel::Grenades": "_grenades",
    "WorldEntitiesModel::SettlementCash": "_settlementCashModels",
    "WorldEntitiesModel::Vehicles": "_vehicles",
    "WorldEntitiesModel::Cars": "_cars",
    "WorldEntitiesModel::Helicopters": "_helicopters",
    "WorldEntitiesModel::LocationDoors": "_locationDoors",
    "WorldEntitiesModel::FurnitureLoots": "_furnitureLoots",
    "WorldEntitiesModel::BuildingLoots": "_buildingLoots",
    "WorldEntitiesModel::CashLootNodes": "_cashLootNodes",
    "WorldEntitiesModel::FirstAidCabinetModels": "_firstAidCabinetModels",
    "WorldEntitiesModel::DefenseBlockPublicModels": "_defenseBlockPublicModels",
    "WorldEntitiesModel::CargoProductionWorkbenches": "_cargoProductionWorkbenches",
    "WorldEntitiesModel::CargoChargeWorkbenches": "_cargoChargeWorkbenches",
    "WorldEntitiesModel::CryptoWorkbenchesPublic": "_cryptoWorkbenchPublicModels",
    "WorldEntitiesModel::ArchitectTables": "_architectTables",
    "WorldEntitiesModel::PlotLoots": "_plotLoots",
    "WorldEntitiesModel::Buyers": "_buyers",
    "WorldEntitiesModel::AlarmLocationDescription": "_alarmLocationDescription",
    "WorldEntitiesModel::SecurityAlarmBuildings": "_securityAlarmBuildings",
    "WorldEntitiesModel::CargoSellers": "_cargoSellers",
    "WorldEntitiesModel::BarterTraders": "_barterTraders",
    "WorldEntitiesModel::CharacterLaunderers": "_characterLaunderers",
    "WorldEntitiesModel::CashWithdrawal": "_cashWithdrawal",
    "WorldEntitiesModel::BankManagers": "_bankManagers",
    "WorldEntitiesModel::RouletteModels": "_rouletteModels",
    "BattleModel::CharacterSlotsModelLegacy": "BattleCharacterSlotsModel",
    "PlayerEntityModel::EntityId": "Id",
    "PlayerEntityModel::BattleCharacterModel": "ServerModel",
    "StaminaModel::ConfigRecovery": "Config",
}

# Consumed constants that stay as they are: native/Unity layout the dump does not
# describe, static-only classes, or leftovers without a successor or consumer.
KEPT = {
    "ReferenceData::Value", "Description::Name",
    "AimAssist::IsActive", "AimAssist::HasTarget", "AimAssist::Correction", "AimAssist::BlockTimer",
    "TextLabelT::Argument", "LocalizationBoxT::Value",
    "HeadView::Neck", "HeadView::Head", "HeadView::Top",
    "TorsoView::Root", "TorsoView::LowerSpine", "TorsoView::UpperSpine",
    "WithWeaponView::LeftArm", "WithWeaponView::RightArm", "WithWeaponView::LeftLeg", "WithWeaponView::RightLeg",
    "LimbIK::Bones", "UnityTransform::native", "UnityTransform::hierarchy", "UnityTransform::index",
    "UnityTransform::matrices", "UnityTransform::parents", "UnityTransform::pointers", "UnityTransform::count",
    "UnityTransform::trs_stride", "LocalTRS::translation", "LocalTRS::rotation", "LocalTRS::scale",
    "Cinemachine::CoreInstance", "Cinemachine::BrainList", "Cinemachine::BrainActiveCameraPrev",
    "Fov::BrainActiveCamera", "Fov::VcamLensFov", "Fov::MixCameras", "Fov::MixupMixer", "Fov::BeuMixup",
    "Fov::BeuUpdaters", "Fov::BeuViewUpdaters", "Fov::AimBrain",
    "BattleModel::BattleCharacterModel", "BattleModel::EntityModelDict", "BattleModel::PlayerEntityModel",
    "BattleModel::WorldEntitiesModelAlt", "BattleCharacterPrivateModel::HealthModelAlt",
    "InventoryItemModel::Data", "InventoryStackModel::Data", "PrimitiveData::ModelData",
    "InventoryItemDescriptions::StaticItemEnum", "InventoryItemDescriptions::StaticCash1",
    "InventoryItemDescriptions::ReferencesItemEnum", "InventoryItemDescriptions::EnumItemsList",
    "EquipSlotsModel::SlotDescriptionId", "EquipSlotsModel::ItemModel", "EquipSlotsModel::DurabilityModel",
    "BuildingCargoModel::Description",
    "WorkbenchWorldModels::CryptoIsActive", "WorkbenchWorldModels::CryptoDescription",
    "WorkbenchWorldModels::CargoOpenDescription", "WorkbenchWorldModels::CargoOpenInteractPoint",
    "WorkbenchWorldModels::ArchitectDescription", "WorkbenchWorldModels::ArchitectDescPos",
    "TraderDescriptions::CargoSellerPos", "TraderDescriptions::BarterTraderPos",
    "TraderDescriptions::BuyerDescription", "TraderDescriptions::BuyerDescPos",
    "TraderDescriptions::LaundererInteract", "TraderDescriptions::CashWithdrawalPoint",
    "TraderDescriptions::BankManagerPoint",
    "TimedEntityModels::UnlockTime", "TimedEntityModels::CastTime",
    "DelayedUseActionModel::StartTs", "DelayedUseActionModel::Action", "DelayedUseActionModel::EndTs",
    "AutoLootAfterBreakModel::AutoLootEntityId", "AutoLootAfterBreakModel::AutoLootEndTs",
    "IdentifiedBase::Index",
    "LocationFurnitureDescription::Description",
    "SettlementCashModel::DescriptionPosition", "SettlementCashModel::TaxEntityId",
    "SettlementCashModel::CashPoint", "SettlementCashModel::TaxPoint", "SettlementCashModel::ConquestPoint",
    "DropClientModel::DataState", "DropClientModel::Position",
    "ScreensUpdater::EntryKey", "InventoryCellsRevealView::PooledContentValue",
}


def strip_model(n: str) -> str:
    for suffix in ("models", "model"):
        if n.endswith(suffix) and len(n) > len(suffix):
            return n[: -len(suffix)]
    return n


def norm(name: str) -> str:
    n = name
    if n.startswith("<"):
        n = n[1:].split(">")[0]
    n = n.lstrip("_")
    if n.startswith("m_"):
        n = n[3:]
    return n.lower()


def latest_upload() -> Path:
    dirs = [d for d in CACHE.iterdir() if d.is_dir() and (d / "provenance.json").exists()]
    if not dirs:
        raise SystemExit("no cached dump - run tools/sdk/fetch_dump.py first")
    return max(dirs, key=lambda d: (d / "provenance.json").stat().st_mtime)


def load_header() -> list[tuple[str, str, int, int, bool]]:
    """(namespace, name, value, line, is_alias) for every numeric constant."""
    out = []
    stack: list[str] = []
    for no, line in enumerate(HEADER.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
        m = NS_RE.match(line)
        if m:
            stack.append(m.group(1))
            continue
        if line.strip() == "}" and stack:
            stack.pop()
            continue
        c = CONST_RE.match(line.strip())
        if not c or not stack:
            continue
        raw = c.group(2).strip()
        try:
            value = int(raw, 0)
            alias = False
        except ValueError:
            value, alias = -1, True
        out.append(("::".join(stack).removeprefix("rr::"), c.group(1), value, no, alias))
    return out


def consumed(header_entries) -> set[str]:
    text = "\n".join(
        p.read_text(encoding="utf-8", errors="replace")
        for p in list((ROOT / "HK").rglob("*.cpp")) + list((ROOT / "HK").rglob("*.h"))
        if p != HEADER
    )
    used = set(re.findall(r"rr::(\w+)::(\w+)", text))
    return {f"{ns}::{name}" for ns, name in used}


def load_dump(upload: Path) -> tuple[dict, dict]:
    prov = json.loads((upload / "provenance.json").read_text())
    meta = json.loads((upload / "meta.json").read_text())
    classes = json.loads((upload / "classes.json").read_text())
    index: dict[str, list] = {}
    for entry in classes:
        name, _size, _bases, members = entry[0], entry[1], entry[2], entry[3]
        index.setdefault(name, []).append(entry)
    globals_rva = {g[0]: g[1] for g in meta["meta"]["globals"]}
    funcs: dict[str, dict[str, int]] = {}
    fpath = upload / "functions.json"
    if fpath.exists():
        for name, methods in json.loads(fpath.read_text()):
            funcs[name.split(".")[-1]] = {m[0]: m[3] for m in methods}
    return prov, {"index": index, "globals": globals_rva, "funcs": funcs}


def ns_votes(globals_rva: dict, short: str) -> set[str]:
    votes = set()
    pat = re.compile(r"^(.*)\." + re.escape(short) + r"_TypeInfo$")
    for name in globals_rva:
        m = pat.match(name)
        if m:
            votes.add(m.group(1))
    return votes


def resolve(index: dict, globals_rva: dict, ns: str, header_names: list[str]) -> tuple[list | None, str]:
    candidates = index.get(ns) or []
    if not candidates:
        return None, "NO-CLASS"
    if len(candidates) == 1:
        return candidates[0], ""
    want = {norm(n) for n in header_names}
    scored = []
    for cand in candidates:
        have = {norm(m[0]) for m in cand[3]}
        votes = ns_votes(globals_rva, ns)
        scored.append((len(want & have), len(votes), cand))
    scored.sort(key=lambda t: (t[0], t[1]), reverse=True)
    best, second = scored[0], scored[1]
    if best[0] == second[0] and best[1] == second[1]:
        return None, "AMBIGUOUS"
    return best[2], ""


def members_at(cls, index: dict, offset: int) -> list[str]:
    """Member names sitting at `offset` on cls or its bases (alias fodder)."""
    out, seen, stack = [], set(), [cls]
    while stack:
        cur = stack.pop()
        if id(cur) in seen:
            continue
        seen.add(id(cur))
        out += [m[0] for m in cur[3] if m[2] == offset]
        for base in cur[2]:
            for base_cls in index.get(base.split(".")[-1]) or index.get(base) or []:
                stack.append(base_cls)
    return out


def walk_members(cls, index: dict, want: str, alias_target: str | None):
    """Look for a member equal to alias_target (then want) on cls or its bases."""
    keys = [k for k in ((alias_target and norm(alias_target)), want) if k]
    seen, stack = set(), [cls]
    while stack:
        cur = stack.pop()
        if id(cur) in seen:
            continue
        seen.add(id(cur))
        for key in keys:
            hit = next((m for m in cur[3] if norm(m[0]) == key), None)
            if hit:
                return hit
        for key in keys:
            framed = strip_model(key)
            hit = next((m for m in cur[3] if strip_model(norm(m[0])) == framed), None)
            if hit:
                return hit
        for base in cur[2]:
            for base_cls in (index.get(base) or []) + (index.get(base.split(".")[-1]) or []):
                stack.append(base_cls)
    return None


def pick_class(index: dict, globals_rva: dict, ns: str, key: str, header_names: list[str]):
    forced = KEY_CLASS.get(key) or NS_CLASS.get(ns)
    if forced:
        cands = index.get(forced) or []
        if not cands:
            return None, "NO-CLASS"
        return (cands[0], "") if len(cands) == 1 else (None, "AMBIGUOUS")
    return resolve(index, globals_rva, ns, header_names)

    print(f"namespace {ns} {{ // size 0x{cls_entry[1]:X}")
    for name, _t, off, _sz, _fl in cls_entry[3]:
        ident = re.sub(r"\W", "", name.replace("k__BackingField", ""))
        print(f"inline constexpr std::uintptr_t {ident:<24} = 0x{off:03X};")
    print("}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--upload", default="")
    ap.add_argument("--all", action="store_true", help="whole header, not just consumed constants")
    ap.add_argument("--emit", default="", help="print a paste-ready block for one class")
    ap.add_argument("--suggest", action="store_true", help="show members still sitting at the old offset")
    ap.add_argument("--apply", action="store_true", help="rewrite moved values into the header")
    args = ap.parse_args()

    upload = Path(args.upload) if args.upload else latest_upload()
    prov, dump = load_dump(upload)
    index, globals_rva = dump["index"], dump["globals"]
    if not prov.get("verified"):
        print("warning: cached dump is unverified (see provenance.json)", file=sys.stderr)

    header = load_header()
    if args.emit:
        ns = args.emit
        names = [n for hns, n, *_ in header if hns == ns]
        cls, why = resolve(index, globals_rva, ns, names)
        if not cls:
            raise SystemExit(f"{ns}: {why}")
        emit(cls, ns)
        return 0

    used = consumed(header)
    by_ns: dict[str, list[str]] = {}
    for ns, name, *_ in header:
        by_ns.setdefault(ns, []).append(name)

    counts = {"OK": 0, "MOVED": 0, "GONE": 0, "AMBIGUOUS": 0, "NO-CLASS": 0, "ALIAS": 0, "BASE": 0, "KEPT": 0}
    problems = []
    rewrites: dict[int, int] = {}
    for ns, name, value, line, alias in header:
        key = f"{ns}::{name}"
        if not args.all and key not in used:
            continue
        if alias:
            counts["ALIAS"] += 1
            continue
        if ns in SKIP_NS:
            counts["ALIAS"] += 1
            continue
        if key in KEPT:
            counts["KEPT"] += 1
            continue
        if ns == "TypeInfo":
            rva = globals_rva.get(f"{ns}.{name}_TypeInfo") or globals_rva.get(name + "_TypeInfo")
            if rva is None:
                rva = next((v for k, v in globals_rva.items() if k.endswith(f".{name}_TypeInfo")), None)
            if rva is None and name == "UnityCamera":
                cand = [v for k, v in globals_rva.items() if k.endswith(".Camera_TypeInfo")]
                rva = cand[0] if len(cand) == 1 else None
            if rva is None:
                counts["GONE"] += 1
                problems.append(f"GONE  {key}:{line} no TypeInfo global")
            elif rva != value:
                counts["MOVED"] += 1
                rewrites[line] = rva
                problems.append(f"MOVED {key}:{line} 0x{value:X} -> 0x{rva:X}")
            else:
                counts["OK"] += 1
            continue

        if name == "Rva":
            methods = dump["funcs"].get(ns) or {}
            rva = methods.get(".ctor") or methods.get("get_Type")
            if rva is None:
                counts["GONE"] += 1
                problems.append(f"GONE  {key}:{line} no ctor/get_Type in functions")
            elif rva != value:
                counts["MOVED"] += 1
                rewrites[line] = rva
                problems.append(f"MOVED {key}:{line} 0x{value:X} -> 0x{rva:X}")
            else:
                counts["OK"] += 1
            continue

        cls, why = pick_class(index, globals_rva, ns, key, by_ns[ns])
        if not cls:
            counts[why] += 1
            problems.append(f"{why} {key}:{line}")
            continue
        hit = walk_members(cls, index, norm(name), ALIASES.get(key))
        if hit is None:
            counts["GONE"] += 1
            near = members_at(cls, index, value)
            tail = f"  [at 0x{value:X}: {', '.join(near[:4])}]" if near and args.suggest else ""
            problems.append(f"GONE  {key}:{line} (class {cls[0]} size 0x{cls[1]:X}){tail}")
        elif hit[2] == 0:
            # generic bases ship without expanded offsets - not verifiable here
            counts["BASE"] += 1
        elif hit[2] != value:
            counts["MOVED"] += 1
            rewrites[line] = hit[2]
            problems.append(f"MOVED {key}:{line} 0x{value:X} -> 0x{hit[2]:X} ({hit[0]})")
        else:
            counts["OK"] += 1

    if args.apply and rewrites:
        lines = HEADER.read_text(encoding="utf-8").splitlines(keepends=True)
        for no, new_value in rewrites.items():
            raw = lines[no - 1]
            repl = f"0x{new_value:03X}"
            lines[no - 1] = re.sub(r"(= *)(0x[0-9A-Fa-f]+|\d+)", lambda m: m.group(1) + repl, raw, count=1)
        HEADER.write_text("".join(lines), encoding="utf-8")
        print(f"applied {len(rewrites)} value(s) to {HEADER.name}")

    print(f"dump: {prov.get('slug')} build {prov.get('build')} upload {prov.get('upload')}")
    print(f"scope: {'all' if args.all else 'consumed'}  " + "  ".join(f"{k}={v}" for k, v in counts.items()))
    for p in problems:
        print("  " + p)
    return 1 if counts["MOVED"] or counts["GONE"] or counts["AMBIGUOUS"] or counts["NO-CLASS"] else 0


if __name__ == "__main__":
    raise SystemExit(main())
