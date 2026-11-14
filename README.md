SAR Reforger Core is a lightweight, modular framework built for Arma Reforger. Designed for high-stakes, small-scale covert and tactical PvE operations, it provides universal, mission-agnostic components and prefabs for scenario creators while keeping individual mission packs clean and modular.

Key Features & Components

Tactical Past-Position Respawning & Anti-Camping (DXTR_AutoRespawnComponent)
* Player positions are logged every 10 seconds. Upon death, players are presented with the choice of spawning at their initial spawn or last known location.
* Players who move less than 2 meters within the timer window trigger dynamic enemy scout dispatches (150m–250m out) to flush them out.

AI Sentry Flares & Dynamic Lighting (DXTR_SentryFlareLogicComponent, DXTR_AIFlashlightControllerComponent, DXTR_SlotAI_LocalLightComponent)
* Sentry teams actively scan for hostiles, launching overhead illumination flares and routing friendly AI groups within 300m directly to ground zero.
* Removes/disables flashlights on friendly AI to preserve concealment during night operations.
* Provides localized ambient light control for spawned AI slots.

Server Dress Code Enforcement (DXTR_DressCodeCheckComponent)
* Monitors player uniform slots (trousers/jackets) upon spawn and at periodic intervals, issuing targeted client countdown warnings before applying a configurable penalty (Kill or Kick).

Persistent Battlefield Garbage Collection (DXTR_GarbageSystem.conf)
* Adjusts garbage collection thresholds (~500m range / 30-minute retention for vehicles / 20-minute retention for everything else) so abandoned vehicles, dropped ordnance, and combat debris remain persistent throughout an operation.

Callsign Sync, Infiltration Overlays & Server Maintenance (DXTR_GroupIdentityComponent, DXTR_PlayerController, DXTR_AutoRestartOnEmptyComponent)
* Synchronizes custom group callsigns across network menus.
* Manages timed, full-opacity infiltration screen overlays.
* Automatically resets dedicated server sessions when empty and dirty (timer is configurable).

For Mission Creators
* Add SAR_Reforger_Core as a dependency to your project and attach the desired DXTR_ components to your GameMode entity (DXTR_PlayerController applies automatically).
* DXTR_SentryFlareLogicComponent also needs to be added directly to the specific AI group or character intended to use it.