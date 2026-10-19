SAR Reforger Core (SAR_Reforger_Core)
1. Scripts (/scripts/Game/)
Game Mode Components (/GameMode/Components/)
DXTR_AutoRespawnComponent.c – Handles automated player respawn behavior according to scenario rules.

DXTR_AutoRestartOnEmptyComponent.c – Monitors player population; automatically triggers scenario restart/cleanup when server or session becomes empty.

DXTR_DressCodeCheckComponent.c – Validates character uniform/equipment compliance (e.g., verifying special forces gear or disguised factions).

DXTR_FactionDisclaimerDialog.c – Spawns UI prompt/dialog upon player spawn displaying faction selection rules or mission disclaimers.

DXTR_FactionLifeManagerComponent.c – Tracks and manages limited lives, ticket pools, or respawn caps per faction.

DXTR_GroupIdentityComponent.c – Assigns and manages custom callsigns, group names, or squad tags.

DXTR_HydrationConfigComponent.c – Configures stamina/survival degradation and hydration mechanics across the scenario.

AI Behaviors (/AI/)
DXTR_AIFlashlightControllerComponent.c – Controls AI light management (enabling, disabling, or suppressing flashlights during stealth/night ops).

DXTR_SentryFlareLogicComponent.c – Triggers defensive/illumination flares when sentries detect player intrusion or enter combat states.

Player & Character (/Player/ & /Character/)
DXTR_PlayerController.c – Core custom player controller extension handling client-side inputs, UI triggers, and game mode events.

DXTR_CharacterStaminaComponent.c – Customized character stamina, fatigue, and physical exertion parameters.

Scenario Framework Extensions (/ScenarioFramework/Components/)
DXTR_ScenarioFrameworkLayerBase_Override.c – Custom override for Scenario Framework layers, extending dynamic spawner/task functionality.

2. Prefabs (/Prefabs/)
Game Mode Managers (/GM/)
DXTR_CoreSF_MP.et – Pre-configured Multiplayer Game Mode manager prefab containing all required core components and managers.

DXTR_CoreSF_SP.et – Single-Player variant of the Game Mode manager optimized for local testing or single-player scenarios.

AI Groups & Waypoints (/Groups/ & /AI/Waypoints/)
DXTR_AIWaypoint_Loiter_Timed.et – Custom waypoint making AI idle/patrol at a location for a specified duration before advancing.

DXTR_AIWaypoint_Scout.et – Specialized scouting waypoint for wide-area reconnaissance behaviors.

DXTR_Group_USSR_SentryTeam.et – OPFOR USSR static or perimeter sentry team prefab.

DXTR_Group_USSR_Driver.et – USSR driver-specific group allocation.

DXTR_Group_USSR_Empty.et – Empty USSR squad structure for dynamic population via script or Scenario Framework.

DXTR_Group_FIA_SentryTeam.et – INDFOR FIA sentry element prefab.

DXTR_Group_CIV_Base.et – Baseline civilian group template.

Characters & Vehicles (/Characters/ & /Vehicles/)
DXTR_Character_USSR_Driver.et – Dedicated USSR military driver unit prefab.

DXTR_UAZ469_PKM_wDriver.et – Armed UAZ-469 (PKM mounted) pre-populated with a USSR AI driver for quick QRF/patrol deployment.

World, Spawning & Utilities (/MP/ & /World/)
DXTR_SpawnPoint_US.et – Custom BLUFOR US spawn point entity compatible with custom loadouts and respawn managers.

DXTR_SCR_CameraManager.et – Specialized camera manager entity handling cinematic cuts, spectator modes, or endgame transitions.

3. Configs & UI (/Configs/ & /UI/)
Configs/Journal/Journal_SAMPLE_OpOrder.conf – Operational Order (OPORD) template for briefing journal entries.

Configs/NameTags/

DXTR_NametagFriendlies.conf & NametagFriendlies.conf – Custom friendly player name-tag rendering distance and visual parameters.

Configs/Systems/GarbageSystem/DXTR_GarbageSystem.conf – Optimized garbage collection settings for corpse, vehicle, and dropped item cleanup.

UI/layouts/Menus/DeployMenu – Custom deployment/faction selection menu layouts.# SAR Reforger Core
Core files and shared script framework for all SAR/DXTR Add-Ons

---

# Module Documentation: SAR Reforger Core

**Repository:** `SAR Reforger Core`  
**Namespace / Prefix:** `DXTR`  
**Target Engine:** Enfusion Engine (Arma Reforger)

---

## 1. Project Root & Core Files

* **`SAR_Reforger_Core.gproj`**  
  The main project configuration file for Workbench. Defines project dependencies, mod parameters, and resource path bindings.
* **`resourceDatabase.rdb`**  
  Workbench internal database tracking compiled game assets and meta file paths.
* **`thumbnail.png`**  
  Mod preview image for the Reforger Workshop and local manager.

---

## 2. Configs (`/Configs`)

Custom system parameters, journals, and overrides applied globally across dependent missions and sub-mods.

### **Journal (`/Configs/Journal`)**

* **`Journal_SAMPLE_OpOrder.conf`**  
  Sample operational order configuration defining default briefing tabs, mission objectives, and briefing diary entries.

### **NameTags (`/Configs/NameTags`)**

* **`DXTR_NametagFriendlies.conf`**  
  Configures HUD nametag rules for friendly players/AI (distance thresholds, opacity, visibility toggles).
* **`NametagFriendlies.conf`**  
  Standard fallback configuration for friendly unit HUD markers.

### **Systems (`/Configs/Systems/GarbageSystem`)**

* **`DXTR_GarbageSystem.conf`**  
  Custom garbage collection configuration implementing long-range and long-duration persistence rules to prevent early despawning of vehicles, weapons, and battlefield debris.

---

## 3. Prefabs (`/Prefabs`)

Reusable entity templates used by dependent missions and Scenario Framework spawners.

### **AI & Waypoints (`/Prefabs/AI/Waypoints`)**

* **`DXTR_AIWaypoint_Scout.et`**  
  Custom AI waypoint prefab used for reconnaissance, patrolling, or dispatching scout response teams.

### **Characters (`/Prefabs/Characters/Factions/OPFOR/USSR_Army`)**

* **`DXTR_Character_USSR_Driver.et`**  
  Pre-configured Soviet driver character entity utilized for motorized patrols and ambient vehicles.

### **GameMode Managers (`/Prefabs/GM`)**

* **`DXTR_CoreSF_MP.et`**  
  Master multiplayer GameMode prefab with pre-configured core `DXTR` components (`AutoRespawn`, `GroupIdentity`, `DressCodeCheckComponent`, and `GroupsManager` overrides) attached for server deployments.
* **`DXTR_CoreSF_SP.et`**  
  Singleplayer/Testing variation of the core GameMode prefab.

### **Groups (`/Prefabs/Groups`)**

* **`DXTR_Group_CIV_Base.et`** (`/CIV`) — Base civilian AI group template.
* **`DXTR_Group_FIA_SentryTeam.et`** (`/INDFOR`) — FIA sentry team equipped with sentry flare components for perimeter alerting.
* **`DXTR_Group_USSR_Driver.et`** (`/OPFOR`) — OPFOR driver/vehicle crew element.
* **`DXTR_Group_USSR_Empty.et`** (`/OPFOR`) — Lightweight/empty group template for dynamic script spawning.
* **`DXTR_Group_USSR_SentryTeam.et`** (`/OPFOR`) — OPFOR sentry team with flare support.

### **Spawning (`/Prefabs/MP/Spawning`)**

* **`DXTR_SpawnPoint_US.et`**  
  Custom US faction spawn point prefab instantiated at runtime for permanent base/LZ respawns.

### **Vehicles (`/Prefabs/Vehicles/Wheeled/UAZ469`)**

* **`DXTR_UAZ469_PKM_wDriver.et`**  
  Pre-crewed armed UAZ-469 armed with a PKM, ready for immediate QRF dispatch or ambient spawn.

### **World (`/Prefabs/World/Game`)**

* **`DXTR_SCR_CameraManager.et`**  
  Customized camera manager entity handling default view behavior and scenario transitions.

---

## 4. Scripts (`/scripts/Game`)

Enforce Script (`.c`) architecture providing the core mechanics for all dependent SAR modules.
