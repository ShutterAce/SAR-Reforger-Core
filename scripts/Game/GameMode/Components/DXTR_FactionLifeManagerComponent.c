[ComponentEditorProps(category: "GameMode/Components", description: "Manages limited player lives, faction slot burning, and slot attrition based on map capacity.")]
class DXTR_FactionLifeManagerComponentClass : SCR_BaseGameModeComponentClass
{
}

class DXTR_FactionLifeManagerComponent : SCR_BaseGameModeComponent
{
	[Attribute("FIA", UIWidgets.EditBox, "Faction key to enforce life/slot limits on.")]
	protected string m_sTargetFactionKey;

	[Attribute("2", UIWidgets.EditBox, "Starting lives allocated per map slot (e.g., 1, 2, 3). Total pool = Map Slots * Lives Per Slot.")]
	protected int m_iLivesPerSlot;

	[Attribute("10", UIWidgets.EditBox, "Seconds player has to accept respawn before forfeiting slot.")]
	protected float m_fRespawnPromptTimeout;

	[Attribute("120", UIWidgets.EditBox, "Disconnect grace period in seconds before the slot is forfeited.")]
	protected float m_fDisconnectGracePeriod;

	[Attribute("LIMITED LIVES FACTION", UIWidgets.EditBox, "Disclaimer dialog title.")]
	protected string m_sDisclaimerTitle;

	[Attribute("You are selecting a faction with limited lives. If you lose all lives, your slot is permanently destroyed for this match.", UIWidgets.EditBox, "Disclaimer dialog text.")]
	protected string m_sDisclaimerText;

	protected static const int GRACE_CHECK_INTERVAL_MS = 5000;
	protected static const int KICK_DELAY_MS = 1000;

	// Server-side State Tracking
	protected int m_iInitialMapSlots;
	protected int m_iBurnedSlots;
	protected ref map<string, int> m_mPlayerLives = new map<string, int>();          // identity -> remaining lives
	protected ref map<int, string> m_mPlayerIdToIdentity = new map<int, string>();   // active playerId -> identity
	protected ref map<string, float> m_mDisconnectTime = new map<string, float>();   // identity -> world time (ms)

	//------------------------------------------------------------------------------------------------
	override void OnGameModeStart()
	{
		super.OnGameModeStart();

		if (!Replication.IsServer())
			return;

		// 1. Read native map slots dynamically from the Faction/Player Manager
		m_iInitialMapSlots = FetchMapFactionSlots(m_sTargetFactionKey);

		SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
		if (gameMode)
		{
			gameMode.GetOnPlayerSpawned().Insert(OnPlayerSpawnedHandler);
			gameMode.GetOnPlayerKilled().Insert(OnPlayerKilledHandler);
			gameMode.GetOnPlayerDisconnected().Insert(OnPlayerDisconnectedHandler);
		}

		GetGame().GetCallqueue().CallLater(CheckDisconnectTimeouts, GRACE_CHECK_INTERVAL_MS, true);

		int totalLifePool = m_iInitialMapSlots * m_iLivesPerSlot;
		Print(string.Format("[FactionLifeManager] Initialized for %1 | Map Slots: %2 | Lives Per Slot: %3 | Total Life Pool: %4", 
			m_sTargetFactionKey, m_iInitialMapSlots, m_iLivesPerSlot, totalLifePool), LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	override void OnGameModeEnd(SCR_GameModeEndData data)
	{
		super.OnGameModeEnd(data);

		if (!Replication.IsServer())
			return;

		SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
		if (gameMode)
		{
			gameMode.GetOnPlayerSpawned().Remove(OnPlayerSpawnedHandler);
			gameMode.GetOnPlayerKilled().Remove(OnPlayerKilledHandler);
			gameMode.GetOnPlayerDisconnected().Remove(OnPlayerDisconnectedHandler);
		}

		GetGame().GetCallqueue().Remove(CheckDisconnectTimeouts);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnPlayerSpawnedHandler(int playerId, IEntity controlledEntity)
	{
		if (!Replication.IsServer())
			return;

		Faction faction = SCR_FactionManager.SGetPlayerFaction(playerId);
		if (!faction || faction.GetFactionKey() != m_sTargetFactionKey)
			return;

		string identity = GetPlayerIdentity(playerId);
		if (identity.IsEmpty())
			return;

		m_mPlayerIdToIdentity.Set(playerId, identity);
		m_mDisconnectTime.Remove(identity); // reconnected within grace period

		int lives;
		if (!m_mPlayerLives.Find(identity, lives))
		{
			m_mPlayerLives.Set(identity, m_iLivesPerSlot);
			return;
		}

		if (lives <= 0)
			KickForBurnedSlot(playerId);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnPlayerKilledHandler(notnull SCR_InstigatorContextData instigatorContextData)
	{
		if (!Replication.IsServer())
			return;

		int playerId = instigatorContextData.GetVictimPlayerID();
		if (playerId <= 0)
			return;

		string identity;
		if (!m_mPlayerIdToIdentity.Find(playerId, identity))
			return;

		int lives;
		if (!m_mPlayerLives.Find(identity, lives) || lives <= 0)
			return;

		lives--;
		m_mPlayerLives.Set(identity, lives);

		Print(string.Format("[FactionLifeManager] Player %1 killed. Remaining lives: %2", playerId, lives), LogLevel.NORMAL);

		if (lives <= 0)
			BurnSlot(playerId);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnPlayerDisconnectedHandler(int playerId, KickCauseCode cause, int timeout)
	{
		if (!Replication.IsServer())
			return;

		string identity;
		if (!m_mPlayerIdToIdentity.Find(playerId, identity))
			return;

		m_mPlayerIdToIdentity.Remove(playerId);

		int lives;
		if (!m_mPlayerLives.Find(identity, lives) || lives <= 0)
			return;

		m_mDisconnectTime.Set(identity, GetGame().GetWorld().GetWorldTime());
	}

	//------------------------------------------------------------------------------------------------
	void CheckDisconnectTimeouts()
	{
		if (m_mDisconnectTime.IsEmpty())
			return;

		float now = GetGame().GetWorld().GetWorldTime();
		float graceMs = m_fDisconnectGracePeriod * 1000;

		array<string> expired = {};
		foreach (string identity, float t : m_mDisconnectTime)
		{
			if (now - t >= graceMs)
				expired.Insert(identity);
		}

		foreach (string identity : expired)
		{
			m_mDisconnectTime.Remove(identity);
			m_mPlayerLives.Set(identity, 0);
			m_iBurnedSlots++;
			Print(string.Format("[FactionLifeManager] Disconnect grace expired. Slot forfeited. Max slots remaining: %1", GetMaxFactionSlots()), LogLevel.WARNING);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void BurnSlot(int playerId)
	{
		m_iBurnedSlots++;
		Print(string.Format("[FactionLifeManager] Permanent attrition. %1 max slots now: %2", m_sTargetFactionKey, GetMaxFactionSlots()), LogLevel.WARNING);

		KickForBurnedSlot(playerId);
	}

	//------------------------------------------------------------------------------------------------
	protected void KickForBurnedSlot(int playerId)
	{
		GetGame().GetCallqueue().CallLater(KickPlayerDelayed, KICK_DELAY_MS, false, playerId);
	}

	void KickPlayerDelayed(int playerId)
	{
		PlayerManager playerMgr = GetGame().GetPlayerManager();
		if (playerMgr && playerMgr.IsPlayerConnected(playerId))
			playerMgr.KickPlayer(playerId, PlayerManagerKickReason.KICK, 0);
	}

	//------------------------------------------------------------------------------------------------
	// Dynamically calculates remaining faction capacity based on map slots minus burned slots
	int GetMaxFactionSlots()
	{
		return Math.Max(m_iInitialMapSlots - m_iBurnedSlots, 0);
	}

	//------------------------------------------------------------------------------------------------
	// Queries native map capacity for the target faction
	protected int FetchMapFactionSlots(string factionKey)
	{
		SCR_FactionManager factionMgr = SCR_FactionManager.Cast(GetGame().GetFactionManager());
		if (factionMgr)
		{
			SCR_Faction faction = SCR_Faction.Cast(factionMgr.GetFactionByKey(factionKey));
			if (faction && faction.GetPlayerLimit() > 0)
				return faction.GetPlayerLimit();
		}
		
		PlayerManager playerMgr = GetGame().GetPlayerManager();
		if (playerMgr && playerMgr.GetPlayerCount() > 0)
			return playerMgr.GetPlayerCount();

		return 8; // Fallback default if unassigned in editor
	}

	//------------------------------------------------------------------------------------------------
	bool CanJoinRestrictedFaction(string factionKey, int requestingPlayerId = -1)
	{
		if (factionKey != m_sTargetFactionKey)
			return true;

		if (requestingPlayerId > 0)
		{
			int lives;
			if (m_mPlayerLives.Find(GetPlayerIdentity(requestingPlayerId), lives) && lives <= 0)
				return false;
		}

		int count = GetActiveFactionPlayerCount(factionKey) + m_mDisconnectTime.Count();
		int max = GetMaxFactionSlots();

		if (count >= max)
		{
			Print(string.Format("[FactionLifeManager] Join denied for %1. Current: %2 / Max: %3", factionKey, count, max), LogLevel.WARNING);
			return false;
		}

		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected int GetActiveFactionPlayerCount(string factionKey)
	{
		PlayerManager playerMgr = GetGame().GetPlayerManager();
		if (!playerMgr)
			return 0;

		array<int> playerIds = {};
		playerMgr.GetPlayers(playerIds);

		int count;
		foreach (int pId : playerIds)
		{
			Faction faction = SCR_FactionManager.SGetPlayerFaction(pId);
			if (faction && faction.GetFactionKey() == factionKey)
				count++;
		}
		return count;
	}

	//------------------------------------------------------------------------------------------------
	protected string GetPlayerIdentity(int playerId)
	{
		string id = GetGame().GetBackendApi().GetPlayerIdentityId(playerId);
		if (id.IsEmpty())
		{
			PlayerManager playerMgr = GetGame().GetPlayerManager();
			if (playerMgr)
				id = playerMgr.GetPlayerName(playerId);
		}
		return id;
	}

	//------------------------------------------------------------------------------------------------
	string GetTargetFactionKey() { return m_sTargetFactionKey; }
	int GetLivesPerSlot() { return m_iLivesPerSlot; }
	string GetDisclaimerTitle() { return m_sDisclaimerTitle; }
	string GetDisclaimerText() { return m_sDisclaimerText; }
}