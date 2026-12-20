[ComponentEditorProps(category: "GameMode Component", description: "Tracks periodic player locations to create single-use spawn points 10 seconds in the past, cleans up corpses on respawn, and dispatches anti-camping scout teams.")]
class DXTR_AutoRespawnComponentClass : ScriptComponentClass
{
}

class DXTR_AutoRespawnComponent : ScriptComponent
{
	[Attribute("{5A2220DD0C16958B}Prefabs/MP/Spawning/SpawnPoint_US.et", UIWidgets.ResourceNamePicker, "Prefab used for temporary death spawn point", "et")]
	protected ResourceName m_SpawnPointPrefab;

	[Attribute("60", UIWidgets.EditBox, "Time in seconds before the tactical spawn point expires", "s")]
	protected int m_iSpawnPointTimeoutSeconds;

	[Attribute("10", UIWidgets.EditBox, "Interval in seconds to track player position", "s")]
	protected int m_iPositionTrackIntervalSeconds;

	[Attribute("600", UIWidgets.EditBox, "Inactivity threshold in seconds before spawning anti-camping scouts", "s")]
	protected float m_fInactivityThresholdSeconds;

	[Attribute("{B3E7B8DC2BAB8ACC}Prefabs/AI/Waypoints/AIWaypoint_SearchAndDestroy.et", UIWidgets.ResourceNamePicker, "Search and Destroy waypoint prefab given to anti-camping scout teams", "et")]
	protected ResourceName m_sSearchWaypointPrefab;

	// Map Player ID -> Current tracked position (0s past)
	protected ref map<int, vector> m_mPlayerLastPositions = new map<int, vector>();

	// Map Player ID -> Previous tracked position (10s past)
	protected ref map<int, vector> m_mPlayerPrevPositions = new map<int, vector>();

	// Map Player ID -> Active temporary SCR_SpawnPoint entity
	protected ref map<int, SCR_SpawnPoint> m_mPlayerTempSpawns = new map<int, SCR_SpawnPoint>();

	// Map Player ID -> Corpse entity awaiting cleanup on redeploy
	protected ref map<int, IEntity> m_mPlayerCorpses = new map<int, IEntity>();

	// Map Player ID -> Death timestamp (prevents instant purge on initial death transition)
	protected ref map<int, float> m_mPlayerDeathTimes = new map<int, float>();

	// Map Player ID -> token of that player's current expiry timer (lets a stale timer recognise it was superseded)
	protected ref map<int, int> m_mPlayerSpawnTokens = new map<int, int>();
	protected int m_iNextSpawnToken = 0;

	// Anti-Camping Tracking Maps
	protected ref map<int, vector> m_mPlayerStationaryPos = new map<int, vector>();
	protected ref map<int, float> m_mPlayerInactivityTime = new map<int, float>();
	protected ref map<int, bool> m_mPlayerScoutSpawned = new map<int, bool>();

	// Anti-Camping Thresholds
	protected const float MOVEMENT_THRESHOLD_METERS = 2.0;   // Distance threshold to reset timer

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		RplComponent rplComp = RplComponent.Cast(owner.FindComponent(RplComponent));
		if (rplComp && !rplComp.IsMaster())
		{
			// Print("DXTR_DEBUG: OnPostInit - Client instance detected, skipping hooks.", LogLevel.NORMAL);
			return;
		}

		// Print("DXTR_DEBUG: OnPostInit - Server instance initialized. Hooking GameMode events...", LogLevel.NORMAL);

		SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(owner);
		if (gameMode)
		{
			gameMode.GetOnPlayerKilled().Insert(OnDXTRPlayerKilled);
			gameMode.GetOnPlayerSpawned().Insert(OnPlayerSpawned);
			gameMode.GetOnPlayerDisconnected().Insert(OnPlayerDisconnected);
			// Print("DXTR_DEBUG: OnPostInit - Successfully inserted event listeners.", LogLevel.NORMAL);
		}
		else
		{
			// Print("DXTR_DEBUG: OnPostInit - ERROR: Owner is not SCR_BaseGameMode!", LogLevel.ERROR);
		}

		int trackIntervalMS = m_iPositionTrackIntervalSeconds * 1000;
		GetGame().GetCallqueue().CallLater(TrackPlayerPositions, trackIntervalMS, true);
		// Print(string.Format("DXTR_DEBUG: Started position tracking heartbeat every %1 seconds.", m_iPositionTrackIntervalSeconds), LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	// Surface Detection via Physics Raycast
	//------------------------------------------------------------------------------------------------
	protected vector GetGroundOrObjectHeight(vector originPos)
	{
		vector startPos = originPos;
		startPos[1] = startPos[1] + 20.0;

		vector endPos = originPos;
		endPos[1] = endPos[1] - 10.0;

		TraceParam trace = new TraceParam();
		trace.Start = startPos;
		trace.End = endPos;
		trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS;

		float hitFraction = GetGame().GetWorld().TraceMove(trace, null);
		if (hitFraction < 1.0)
		{
			vector hitPos = startPos + (endPos - startPos) * hitFraction;
			hitPos[1] = hitPos[1] + 0.2;
			return hitPos;
		}

		originPos[1] = GetGame().GetWorld().GetSurfaceY(originPos[0], originPos[2]) + 0.2;
		return originPos;
	}

	//------------------------------------------------------------------------------------------------
	// Rolling Position Heartbeat & Inactivity Evaluation
	//------------------------------------------------------------------------------------------------
	protected void TrackPlayerPositions()
	{
		array<int> playerIds = new array<int>();
		GetGame().GetPlayerManager().GetPlayers(playerIds);

		if (playerIds.Count() == 0)
			return;

		foreach (int playerId : playerIds)
		{
			IEntity playerEntity = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
			if (playerEntity)
			{
				vector currentPos = GetGroundOrObjectHeight(playerEntity.GetOrigin());
				
				// Store the position from 10 seconds ago before overwriting current
				vector lastPos;
				if (m_mPlayerLastPositions.Find(playerId, lastPos))
				{
					m_mPlayerPrevPositions.Set(playerId, lastPos);
				}
				else
				{
					m_mPlayerPrevPositions.Set(playerId, currentPos);
				}

				m_mPlayerLastPositions.Set(playerId, currentPos);
				// Print(string.Format("DXTR_DEBUG: [Heartbeat] Sampled Player ID %1 at position %2", playerId, currentPos), LogLevel.NORMAL);

				// Evaluate Player Movement / Anti-Camping Logic
				CheckPlayerInactivity(playerId, currentPos, playerEntity);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	// Anti-Camping Logic
	//------------------------------------------------------------------------------------------------
	protected void CheckPlayerInactivity(int playerId, vector currentPos, IEntity playerEntity)
	{
		vector lastStationaryPos;
		if (!m_mPlayerStationaryPos.Find(playerId, lastStationaryPos))
		{
			m_mPlayerStationaryPos.Set(playerId, currentPos);
			m_mPlayerInactivityTime.Set(playerId, 0.0);
			m_mPlayerScoutSpawned.Set(playerId, false);
			return;
		}

		float distanceMoved = vector.Distance(currentPos, lastStationaryPos);

		if (distanceMoved > MOVEMENT_THRESHOLD_METERS)
		{
			// Player moved: reset position anchor and timer
			m_mPlayerStationaryPos.Set(playerId, currentPos);
			m_mPlayerInactivityTime.Set(playerId, 0.0);
			m_mPlayerScoutSpawned.Set(playerId, false);
			return;
		}

		// Increment timer by heartbeat interval duration
		float currentInactivity = 0;
		m_mPlayerInactivityTime.Find(playerId, currentInactivity);
		currentInactivity += m_iPositionTrackIntervalSeconds;
		m_mPlayerInactivityTime.Set(playerId, currentInactivity);

		bool bAlreadySpawned = false;
		m_mPlayerScoutSpawned.Find(playerId, bAlreadySpawned);

		if (currentInactivity >= m_fInactivityThresholdSeconds && !bAlreadySpawned)
		{
			SpawnAntiCampingScoutTeam(currentPos, playerEntity);
			m_mPlayerScoutSpawned.Set(playerId, true);
		}
	}

	protected void SpawnAntiCampingScoutTeam(vector playerPos, IEntity playerEntity)
	{
		string factionPrefab = "{2E9C920C3ACA2C6F}Prefabs/Groups/INDFOR/Group_FIA_ReconTeam.et";

		if (playerEntity)
		{
			FactionAffiliationComponent factionComp = FactionAffiliationComponent.Cast(playerEntity.FindComponent(FactionAffiliationComponent));
			if (factionComp)
			{
				Faction currentFaction = factionComp.GetAffiliatedFaction();
				if (currentFaction && currentFaction.GetFactionKey() == "US")
				{
					if (Math.RandomIntInclusive(0, 1) == 1)
						factionPrefab = "{2E9C920C3ACA2C6F}Prefabs/Groups/INDFOR/Group_FIA_ReconTeam.et";
					else
						factionPrefab = "{06F0C9675883F18A}Prefabs/Groups/OPFOR/KLMK/Group_USSR_ReconTeam.et";
				}
			}
		}

		// Offset spawn location 150m to 250m away at a random angle
		float angle = Math.RandomFloat(0, 360) * Math.DEG2RAD;
		float distance = Math.RandomFloat(150.0, 250.0);

		vector spawnOffset = Vector(Math.Cos(angle) * distance, 0, Math.Sin(angle) * distance);
		vector spawnPos = playerPos + spawnOffset;
		spawnPos[1] = GetGame().GetWorld().GetSurfaceY(spawnPos[0], spawnPos[2]);

		EntitySpawnParams params = new EntitySpawnParams();
		params.Transform[3] = spawnPos;

		Resource resource = Resource.Load(factionPrefab);
		if (!resource.IsValid())
			return;

		IEntity spawnedGroupEntity = GetGame().SpawnEntityPrefab(resource, GetGame().GetWorld(), params);
		SCR_AIGroup aiGroup = SCR_AIGroup.Cast(spawnedGroupEntity);

		if (!aiGroup)
			return;

		// Create Search & Destroy Waypoint on top of player's location
		Resource wpResource = Resource.Load(m_sSearchWaypointPrefab);
		if (!wpResource.IsValid())
		{
			Print("[DXTR_AutoRespawn] ERROR: Search and Destroy waypoint prefab is invalid. Scout team has no orders.", LogLevel.ERROR);
		}
		else
		{
			EntitySpawnParams wpParams = new EntitySpawnParams();
			wpParams.Transform[3] = playerPos;

			AIWaypoint searchAndDestroyWP = AIWaypoint.Cast(GetGame().SpawnEntityPrefab(wpResource, GetGame().GetWorld(), wpParams));
			if (searchAndDestroyWP)
			{
				aiGroup.AddWaypoint(searchAndDestroyWP);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	// Death Logic
	//------------------------------------------------------------------------------------------------
	void OnDXTRPlayerKilled(SCR_InstigatorContextData data)
	{
		if (!data)
			return;

		IEntity victimEntity = data.GetVictimEntity();
		if (!victimEntity)
			return;

		int playerId = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(victimEntity);
		// Print(string.Format("DXTR_DEBUG: OnDXTRPlayerKilled triggered for Player ID: %1", playerId), LogLevel.NORMAL);

		if (playerId <= 0)
			return;

		// Record death timestamp
		m_mPlayerDeathTimes.Set(playerId, GetGame().GetWorld().GetWorldTime());

		// Reset anti-camping timers for this player
		m_mPlayerStationaryPos.Remove(playerId);
		m_mPlayerInactivityTime.Remove(playerId);
		m_mPlayerScoutSpawned.Remove(playerId);

		// Store corpse entity for delayed deletion when player redeploys
		CleanupCorpse(playerId);
		m_mPlayerCorpses.Set(playerId, victimEntity);

		// Clear existing spawn point for this player
		CleanupTempSpawnPoint(playerId);

		// Get spawn location (Uses position from 10 seconds in the past)
		vector spawnPos;
		if (m_mPlayerPrevPositions.Find(playerId, spawnPos))
		{
			spawnPos = GetGroundOrObjectHeight(spawnPos);
			// Print(string.Format("DXTR_DEBUG: Found 10-second past position for Player ID %1: %2", playerId, spawnPos), LogLevel.NORMAL);
		}
		else if (m_mPlayerLastPositions.Find(playerId, spawnPos))
		{
			spawnPos = GetGroundOrObjectHeight(spawnPos);
			// Print(string.Format("DXTR_DEBUG: Fallback to last position for Player ID %1: %2", playerId, spawnPos), LogLevel.NORMAL);
		}
		else
		{
			spawnPos = GetGroundOrObjectHeight(victimEntity.GetOrigin());
			// Print(string.Format("DXTR_DEBUG: Fallback to corpse position: %1", spawnPos), LogLevel.WARNING);
		}

		// Spawn recovery point
		EntitySpawnParams params = new EntitySpawnParams();
		params.Transform[3] = spawnPos;

		Resource resource = Resource.Load(m_SpawnPointPrefab);
		if (!resource.IsValid())
		{
			// Print(string.Format("DXTR_DEBUG: ERROR: Failed to load m_SpawnPointPrefab: %1", m_SpawnPointPrefab), LogLevel.ERROR);
			return;
		}

		SCR_SpawnPoint pTempSpawn = SCR_SpawnPoint.Cast(GetGame().SpawnEntityPrefab(resource, GetGame().GetWorld(), params));

		if (pTempSpawn)
		{
			pTempSpawn.SetSpawnPointName("Last Known Location (Expires in @ 60 seconds)");
			pTempSpawn.SetFactionKey("US");

			m_mPlayerTempSpawns.Set(playerId, pTempSpawn);

			// Print(string.Format("DXTR_DEBUG: SUCCESS! Created SCR_SpawnPoint for Player ID %1 at %2", playerId, spawnPos), LogLevel.NORMAL);

			m_iNextSpawnToken++;
			int token = m_iNextSpawnToken;
			m_mPlayerSpawnTokens.Set(playerId, token);

			int timeoutMS = m_iSpawnPointTimeoutSeconds * 1000;
			GetGame().GetCallqueue().CallLater(OnSpawnPointExpired, timeoutMS, false, playerId, token);
			// Print(string.Format("DXTR_DEBUG: Armed expiry timer for %1 seconds.", m_iSpawnPointTimeoutSeconds), LogLevel.NORMAL);
		}
	}

	//------------------------------------------------------------------------------------------------
	// Spawn & Disconnect Handlers
	//------------------------------------------------------------------------------------------------
	protected void OnPlayerSpawned(int playerId, IEntity playerEntity)
	{
		float deathTime;
		if (m_mPlayerDeathTimes.Find(playerId, deathTime))
		{
			float currentTime = GetGame().GetWorld().GetWorldTime();
			if ((currentTime - deathTime) < 3000)
			{
				// Print(string.Format("DXTR_DEBUG: OnPlayerSpawned ignored for Player ID %1 (death transition).", playerId), LogLevel.NORMAL);
				return;
			}
		}

		// Print(string.Format("DXTR_DEBUG: OnPlayerSpawned - Player ID %1 redeployed. Cleaning up recovery point and corpse.", playerId), LogLevel.NORMAL);

		// Reset anti-camping tracker anchors on new spawn
		m_mPlayerStationaryPos.Remove(playerId);
		m_mPlayerInactivityTime.Remove(playerId);
		m_mPlayerScoutSpawned.Remove(playerId);

		CleanupTempSpawnPoint(playerId);
		CleanupCorpse(playerId);
	}

	protected void OnPlayerDisconnected(int playerId)
	{
		// Print(string.Format("DXTR_DEBUG: OnPlayerDisconnected - Player ID %1 disconnected.", playerId), LogLevel.NORMAL);
		m_mPlayerLastPositions.Remove(playerId);
		m_mPlayerPrevPositions.Remove(playerId);
		m_mPlayerDeathTimes.Remove(playerId);
		m_mPlayerStationaryPos.Remove(playerId);
		m_mPlayerInactivityTime.Remove(playerId);
		m_mPlayerScoutSpawned.Remove(playerId);
		CleanupTempSpawnPoint(playerId);
		CleanupCorpse(playerId);
	}

	protected void OnSpawnPointExpired(int playerId, int token)
	{
		// Ignore timers that were superseded by a newer death, or whose spawn point was already cleaned up
		int currentToken;
		if (!m_mPlayerSpawnTokens.Find(playerId, currentToken) || currentToken != token)
			return;

		// Print(string.Format("DXTR_DEBUG: OnSpawnPointExpired - Expiration timer elapsed for Player ID %1.", playerId), LogLevel.NORMAL);
		CleanupTempSpawnPoint(playerId);
	}

	protected void CleanupTempSpawnPoint(int playerId)
	{
		m_mPlayerSpawnTokens.Remove(playerId);

		SCR_SpawnPoint pSpawn;
		if (m_mPlayerTempSpawns.Find(playerId, pSpawn))
		{
			if (pSpawn)
			{
				// Print(string.Format("DXTR_DEBUG: Deleting SCR_SpawnPoint for Player ID %1.", playerId), LogLevel.NORMAL);
				SCR_EntityHelper.DeleteEntityAndChildren(pSpawn);
			}
			m_mPlayerTempSpawns.Remove(playerId);
		}
	}

	protected void CleanupCorpse(int playerId)
	{
		IEntity corpse;
		if (m_mPlayerCorpses.Find(playerId, corpse))
		{
			if (corpse)
			{
				// Print(string.Format("DXTR_DEBUG: Deleting corpse entity for Player ID %1 on redeploy.", playerId), LogLevel.NORMAL);
				SCR_EntityHelper.DeleteEntityAndChildren(corpse);
			}
			m_mPlayerCorpses.Remove(playerId);
		}
	}

	override void OnDelete(IEntity owner)
	{
		GetGame().GetCallqueue().Remove(TrackPlayerPositions);
		GetGame().GetCallqueue().Remove(OnSpawnPointExpired);

		SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(owner);
		if (gameMode)
		{
			gameMode.GetOnPlayerKilled().Remove(OnDXTRPlayerKilled);
			gameMode.GetOnPlayerSpawned().Remove(OnPlayerSpawned);
			gameMode.GetOnPlayerDisconnected().Remove(OnPlayerDisconnected);
		}
		super.OnDelete(owner);
	}
}