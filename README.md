# SAR Reforger Core

Various entities used in SAR scenarios.

## Overview

**SAR Reforger Core** is a lightweight, modular framework built for Arma Reforger. Designed for high-stakes, small-scale covert and tactical PvE operations, it provides universal, mission-agnostic components and prefabs for scenario creators while keeping individual mission packs clean and modular.

## Key Features & Components

### Tactical Past-Position Respawning (`DXTR_AutoRespawnComponent`)
* **Description:** Logs player positions every 10 seconds. Upon death, players can choose to spawn at their initial spawn or their last known location.
* **Usage:** Attach to your `GameMode` entity.

### Explosion & Destroyed Vehicle AI Alerts (`DXTR_ExplosionAlertComponent`)
* **Description:** Universally listens for destroyed vehicles (including C4/explosions with no detected shooter) and dispatches nearby AI groups to investigate the wreckage with a `Search and Destroy` waypoint.
* **Usage:** Attach to your `GameMode` entity. Configure alert radius, faction matching, and debug logging in the Inspector.

### Group-Size Counter Action (`DXTR_ActionIncrementCounterByGroupSize`)
* **Description:** Increments a `SCR_ScenarioFrameworkLogicCounter` by the actual number of agents in an AI group (with a configurable delay so groups finish spawning) instead of counting the entire slot as `1`. Falls back to `1` if no group is found.
* **Usage:** Add to a Scenario Framework action list (e.g., on an AI slot or Logic Counter). Set `m_sCounterName` (optional if attached directly on the Counter), `m_fCountDelay`, and `m_bDebugLogging`.

### AI Sentry Flares (`DXTR_SentryFlareLogicComponent`)
* **Description:** Sentry teams actively scan for hostiles, launching overhead illumination flares and routing friendly AI groups within 300m directly to ground zero. Also broadcasts a static `ScriptInvoker` event (`GetOnFlareLaunched`) so dependent mods can react without coupling Core to mission-specific logic.
* **Usage:** Attach directly to the specific AI group or character intended to use it.

### Localized AI Slot Lighting (`DXTR_SlotAI_LocalLightComponent`)
* **Description:** Provides localized ambient light control for spawned AI slots.
* **Usage:** Attach to your `GameMode` entity (or target AI slots as needed).

### Server Dress Code Enforcement (`DXTR_DressCodeCheckComponent`)
* **Description:** Monitors player uniform slots (trousers/jackets) upon spawn and at periodic intervals, issuing targeted client countdown warnings before applying a configurable penalty (Kill or Kick).
* **Usage:** Attach to your `GameMode` entity and configure required slots, grace period, and penalty type.

### Group Callsign Sync (`DXTR_GroupIdentityComponent`)
* **Description:** Synchronizes custom group callsigns across network menus.
* **Usage:** Attach to your `GameMode` entity.

### Custom Friendly Nametags (`DXTR_NametagFriendlies.conf`)
* **Description:** Custom friendly HUD nametag configuration visible out to 20 meters.
* **Usage:** Assign `Configs/NameTags/DXTR_NametagFriendlies.conf` to `SCR_NametagConfigComponent` on your `GameMode` entity.

### Automated Server Maintenance (`DXTR_AutoRestartOnEmptyComponent`)
* **Description:** Automatically resets dedicated server sessions when empty and dirty (timer is configurable).
* **Usage:** Attach to your `GameMode` entity and configure the toggle and timer attributes.

## Quick Setup for Mission Creators

These components can be used individually or in combination with each other as needed:

1. Add `SAR_Reforger_Core` as a dependency to your project and attach the desired `DXTR_` components to your `GameMode` entity.
2. Assign `Configs/NameTags/DXTR_NametagFriendlies.conf` to `SCR_NametagConfigComponent` on your `GameMode` entity to enable 20m friendly nametags.
3. Add `DXTR_SentryFlareLogicComponent` directly to the specific AI group or character intended to use it.

---

## Disclosure

Contains AI-assisted content.

## License

Copyright (c) 2026 ShutterAce66

This project is licensed under the **Arma Public License Share Alike (APL-SA)**. See the [LICENSE](LICENSE) file or [Bohemia Interactive's License Page](https://www.bohemia.net/community/licenses/arma-public-license-share-alike) for details.