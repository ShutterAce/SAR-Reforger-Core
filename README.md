# SAR Reforger Core (`SAR_Reforger_Core`)
> Core files, custom components, and shared Enforce Script framework for all SAR/DXTR Add-Ons.

---

## Technical Overview

* **Namespace / Prefix:** `DXTR`
* **Target Engine:** Enfusion Engine (Arma Reforger)
* **Framework:** Scenario Framework / Enforce Script (`.c`)

---

## 1. Project Root & Core Files

* **`SAR_Reforger_Core.gproj`**  
  Main project configuration file for Workbench. Defines project dependencies, mod parameters, and resource path bindings.
* **`resourceDatabase.rdb`**  
  Workbench internal database tracking compiled game assets and meta file paths.
* **`thumbnail.png`**  
  Mod preview image for the Reforger Workshop and local manager.

---

## 2. Scripts (`/scripts/Game/`)

### Game Mode Components (`/GameMode/Components/`)
* **`DXTR_AutoRespawnComponent.c`**  
  Handles automated player respawn behavior according to scenario rules.
* **`DXTR_AutoRestartOnEmptyComponent.c`**  
  Monitors player population; automatically triggers scenario restart/cleanup when the server or session becomes empty.
* **`DXTR_DressCodeCheckComponent.c`**  
  Validates character uniform/equipment compliance (e.g., verifying special forces gear or disguised factions).
* **`DXTR_FactionDisclaimerDialog.c`**  
  Spawns UI prompt/dialog upon player spawn displaying faction selection rules or mission disclaimers.
* **`DXTR_FactionLifeManagerComponent.c`**  
  Tracks and manages limited lives, ticket pools, or respawn caps per faction.
* **`DXTR_GroupIdentityComponent.c`**  
  Assigns and manages custom callsigns, group names, or squad tags.
* **`DXTR_HydrationConfigComponent.c`**  
  Configures stamina/survival degradation and hydration mechanics across the scenario.

### AI Behaviors (`/AI/`)
* **`DXTR_AIFlashlightControllerComponent.c`**  
  Controls AI light management (enabling, disabling, or suppressing flashlights during stealth/night ops).
* **`DXTR_SentryFlareLogicComponent.c`**  
  Triggers defensive/illumination flares when sentries detect player intrusion or enter combat states.

### Player & Character (`/Player/` & `/Character/`)
* **`DXTR_PlayerController.c`**  
  Core custom player controller extension handling client-side inputs, UI triggers, and game mode events.
* **`DXTR_CharacterStaminaComponent.c`**  
  Customized character stamina, fatigue, and physical exertion parameters.

### Scenario Framework Extensions (`/ScenarioFramework/Components/`)
* **`DXTR_ScenarioFrameworkLayerBase_Override.c`**  
  Custom override for Scenario Framework layers, extending dynamic spawner/task functionality.

---

## 3. Prefabs (`/Prefabs/`)

### Game Mode Managers (`/GM/`)
* **`DXTR_CoreSF_MP.et`**  
  Master multiplayer GameMode prefab with pre-configured core `DXTR` components (`AutoRespawn`, `GroupIdentity`, `DressCodeCheckComponent`, and `GroupsManager` overrides) attached for server deployments.
* **`DXTR_CoreSF_SP.et`**  
  Single-player/testing variation of the core GameMode manager prefab.

### AI Groups & Waypoints (`/Groups/` & `/AI/Waypoints/`)
* **`DXTR_AIWaypoint_Loiter_Timed.et`**  
  Custom waypoint making AI idle/patrol at a location for a specified duration before advancing.
* **`DXTR_AIWaypoint_Scout.et`**  
  Custom AI waypoint prefab used for reconnaissance, patrolling, or dispatching scout response teams.
* **`DXTR_Group_CIV_Base.et`** (`/CIV`)  
  Base civilian AI group template.
* **`DXTR_Group_FIA_SentryTeam.et`** (`/INDFOR`)  
  FIA sentry team equipped with sentry flare components for perimeter alerting.
* **`DXTR_Group_USSR_SentryTeam.et`** (`/OPFOR`)  
  OPFOR sentry team with flare support.
* **`DXTR_Group_USSR_Driver.et`** (`/OPFOR`)  
  OPFOR driver/vehicle crew element.
* **`DXTR_Group_USSR_Empty.et`** (`/OPFOR`)  
  Lightweight/empty group template for dynamic script spawning.

### Characters & Vehicles (`/Characters/` & `/Vehicles/`)
* **`DXTR_Character_USSR_Driver.et`**  
  Pre-configured Soviet driver character entity utilized for motorized patrols and ambient vehicles.
* **`DXTR_UAZ469_PKM_wDriver.et`**  
  Pre-crewed UAZ-469 armed with a PKM, ready for immediate QRF dispatch or ambient spawn.

### World, Spawning & Utilities (`/MP/` & `/World/`)
* **`DXTR_SpawnPoint_US.et`**  
  Custom US faction spawn point prefab instantiated at runtime for permanent base/LZ respawns.
* **`DXTR_SCR_CameraManager.et`**  
  Customized camera manager entity handling default view behavior, cinematic cuts, and scenario transitions.

---

## 4. Configs & UI (`/Configs/` & `/UI/`)

### Journal (`/Configs/Journal/`)
* **`Journal_SAMPLE_OpOrder.conf`**  
  Sample operational order configuration defining default briefing tabs, mission objectives, and briefing diary entries.

### NameTags (`/Configs/NameTags/`)
* **`DXTR_NametagFriendlies.conf`**  
  Configures HUD nametag rules for friendly players/AI (distance thresholds, opacity, visibility toggles).
* **`NametagFriendlies.conf`**  
  Standard fallback configuration for friendly unit HUD markers.

### Systems (`/Configs/Systems/GarbageSystem/`)
* **`DXTR_GarbageSystem.conf`**  
  Custom garbage collection configuration implementing long-range and long-duration persistence rules to prevent early despawning of vehicles, weapons, and battlefield debris.

### UI Menus (`/UI/layouts/Menus/DeployMenu/`)
* Custom deployment and faction selection menu layouts.
