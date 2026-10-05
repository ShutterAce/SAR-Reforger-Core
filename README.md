# SAR Reforger Core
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
