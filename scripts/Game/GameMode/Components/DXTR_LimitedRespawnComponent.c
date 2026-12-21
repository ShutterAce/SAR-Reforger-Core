// ============================================================================
// DXTR Limited Respawn - v1
//
// Server-side limited lives for PLAYABLE factions, configured per faction from
// $profile:DXTR_LimitedRespawn/config.json (written with defaults on first boot).
//
// Modes (per faction):
//   perPlayer : every player (by Bohemia identity ID) gets <value> plays in total, first spawn included.
//               value 1 = single life.
//   shared    : the faction has <value> lives in total, first spawns included. Any spawn draws one.
//
// A life is charged when a player SPAWNS. A play is lost when the character is DEAD
// (or INCAPACITATED, if downedPolicy is "incapacitated"). A player with no plays left is shown a
// stats hint and kicked back to the server list. Records persist for the whole match.
//
// Spawn gating needs the small modded class in DXTR_LimitedRespawn_GameMode.c
// ============================================================================

enum DXTR_ELRMode
{
	PER_PLAYER,
	SHARED
}

// ---------------------------------------------------------------------------
// Config file. All JSON handling is isolated in this class so a compile problem here
// cannot touch the rest of the component.
// ---------------------------------------------------------------------------
class DXTR_LR_ConfigFile : JsonApiStruct
{
	bool enabled = true;
	int debugLevel = 1;
	string downedPolicy = "incapacitated";
	string rejoinPolicy = "locked";
	int holdSeconds = 120;
	int statsSeconds = 15;
	bool exemptAdmins = false;
	bool kickDepleted = true;
	int hintDelaySeconds = 3;
	ref array<string> factions = new array<string>();
	string help = "hintDelaySeconds = wait this long after a spawn before showing the rules/lives hint (the HUD may not exist yet). kickDepleted false = refuse spawns for depleted players but do not kick them (useful when testing in Workbench, where the host cannot be kicked). factions entries look like KEY:mode:slots:value. mode = perPlayer or shared. Examples: PATRIOTS:perPlayer:10:2 or US:shared:10:20. downedPolicy = incapacitated or dead. rejoinPolicy = locked or ifSlotFree. debugLevel 0 = errors only, 1 = normal, 2 = verbose.";

	void DXTR_LR_ConfigFile()
	{
		RegV("enabled");
		RegV("debugLevel");
		RegV("downedPolicy");
		RegV("rejoinPolicy");
		RegV("holdSeconds");
		RegV("statsSeconds");
		RegV("exemptAdmins");
		RegV("kickDepleted");
		RegV("hintDelaySeconds");
		RegV("factions");
		RegV("help");
	}
}

class DXTR_LR_PlayerRecord
{
	string m_sIdentity;
	int m_iPlayerId = -1;           // current connection, -1 while disconnected
	int m_iPlaysUsed = 0;           // plays spent in the current allotment
	int m_iAllotmentsDrawn = 0;     // how many allotments this identity has drawn this match
	bool m_bDepleted = false;
	bool m_bHoldsSlot = false;
	bool m_bNoticeShown = false;
	bool m_bLifeActive = false;     // spawned and not yet counted as lost
	bool m_bFreeRespawn = false;    // disconnected alive: the next spawn inside the hold is not charged
	int m_iMissingPolls = 0;
	float m_fSpawnTimeMs = 0;       // first spawn of the current allotment
	float m_fHoldExpiryMs = 0;      // 0 = no hold running
}

class DXTR_LR_FactionState
{
	string m_sKey;
	DXTR_ELRMode m_eMode;
	int m_iSlots;
	int m_iValue;                   // plays per player, or total lives for the faction
	int m_iPool;                    // shared mode: lives remaining
	ref map<string, ref DXTR_LR_PlayerRecord> m_mRecords = new map<string, ref DXTR_LR_PlayerRecord>();

	DXTR_LR_PlayerRecord GetRecord(string identity)
	{
		DXTR_LR_PlayerRecord rec;
		m_mRecords.Find(identity, rec);
		return rec;
	}

	int CountSlotHolders()
	{
		int n = 0;
		foreach (string id, DXTR_LR_PlayerRecord rec : m_mRecords)
		{
			if (rec.m_bHoldsSlot)
				n++;
		}
		return n;
	}
}

[ComponentEditorProps(category: "DXTR/GameMode", description: "Limited lives for playable factions: per-player or shared pool, configured per faction from a JSON file in the server profile.")]
class DXTR_LimitedRespawnComponentClass : SCR_BaseGameModeComponentClass
{
}

class DXTR_LimitedRespawnComponent : SCR_BaseGameModeComponent
{
	[Attribute("$profile:DXTR_LimitedRespawn/config.json", UIWidgets.EditBox, "Config file path (written with defaults on first boot)")]
	protected string m_sConfigPath;

	protected const string CONFIG_DIR = "$profile:DXTR_LimitedRespawn";
	protected const int POLL_INTERVAL_MS = 1000;
	protected const int HOLD_SWEEP_INTERVAL_MS = 5000;
	protected const int MISSING_POLLS_BEFORE_LOSS = 2;
	protected const int IDENTITY_RETRIES = 10;
	protected const string SESSION_KEY_PREFIX = "session:";

	protected bool m_bReady = false;
	protected int m_iDebug = 1;
	protected bool m_bDownedCountsAsLoss = true;
	protected bool m_bRejoinIfSlotFree = false;
	protected int m_iHoldSeconds = 120;
	protected int m_iStatsSeconds = 15;
	protected bool m_bExemptAdmins = false;
	protected bool m_bKickDepleted = true;
	protected int m_iHintDelaySeconds = 3;

	protected ref map<string, ref DXTR_LR_FactionState> m_mStates = new map<string, ref DXTR_LR_FactionState>();
	protected ref map<int, string> m_mPlayerIdentity = new map<int, string>();
	protected ref map<int, bool> m_mKickScheduled = new map<int, bool>();
	protected ref map<int, float> m_mLastDenyNoticeMs = new map<int, float>();
	protected ref map<int, bool> m_mRegistering = new map<int, bool>();

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		if (!Replication.IsServer())
			return;

		SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(owner);
		if (!gameMode)
			return;

		gameMode.GetOnPlayerRegistered().Insert(OnLRPlayerRegistered);
		gameMode.GetOnPlayerSpawned().Insert(OnLRPlayerSpawned);
		gameMode.GetOnPlayerDisconnected().Insert(OnLRPlayerDisconnected);

		// Give the faction manager time to exist before building the faction table
		GetGame().GetCallqueue().CallLater(Initialise, 2000, false);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		GetGame().GetCallqueue().Remove(Initialise);
		GetGame().GetCallqueue().Remove(PollLifeStates);
		GetGame().GetCallqueue().Remove(SweepHolds);
		GetGame().GetCallqueue().Remove(KickNow);
		GetGame().GetCallqueue().Remove(ClearKickFlag);
		GetGame().GetCallqueue().Remove(SendHint);
		GetGame().GetCallqueue().Remove(TryRegister);

		SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(owner);
		if (gameMode)
		{
			gameMode.GetOnPlayerRegistered().Remove(OnLRPlayerRegistered);
			gameMode.GetOnPlayerSpawned().Remove(OnLRPlayerSpawned);
			gameMode.GetOnPlayerDisconnected().Remove(OnLRPlayerDisconnected);
		}

		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	// SETUP
	//------------------------------------------------------------------------------------------------
	protected void Initialise()
	{
		DXTR_LR_ConfigFile cfg = LoadConfig();
		if (!cfg.enabled)
		{
			Log(0, "Disabled in config.");
			return;
		}

		m_iDebug = cfg.debugLevel;

		string downed = cfg.downedPolicy;
		downed.ToLower();
		m_bDownedCountsAsLoss = (downed != "dead");

		string rejoin = cfg.rejoinPolicy;
		rejoin.ToLower();
		m_bRejoinIfSlotFree = (rejoin == "ifslotfree");

		m_iHoldSeconds = Math.Max(0, cfg.holdSeconds);
		m_iStatsSeconds = Math.Max(3, cfg.statsSeconds);
		m_bExemptAdmins = cfg.exemptAdmins;
		m_bKickDepleted = cfg.kickDepleted;
		m_iHintDelaySeconds = Math.Max(0, cfg.hintDelaySeconds);

		// Playable faction keys, read from the faction manager
		array<string> playableKeys = {};
		SCR_FactionManager factionManager = SCR_FactionManager.Cast(GetGame().GetFactionManager());
		if (factionManager)
		{
			array<Faction> factions = {};
			factionManager.GetFactionsList(factions);
			foreach (Faction f : factions)
			{
				SCR_Faction sf = SCR_Faction.Cast(f);
				if (sf && sf.IsPlayable())
					playableKeys.Insert(sf.GetFactionKey());
			}
		}

		Log(1, string.Format("Playable factions: %1", FormatList(playableKeys)));

		foreach (string rule : cfg.factions)
			ParseRule(rule, playableKeys);

		if (m_mStates.IsEmpty())
		{
			Log(0, string.Format("No limited factions configured. Edit %1 to add rules such as PATRIOTS:perPlayer:10:2", m_sConfigPath));
			return;
		}

		m_bReady = true;

		// Players who registered before we were ready
		array<int> connectedPlayers = {};
		GetGame().GetPlayerManager().GetPlayers(connectedPlayers);
		foreach (int connectedId : connectedPlayers)
			OnLRPlayerRegistered(connectedId);

		GetGame().GetCallqueue().CallLater(PollLifeStates, POLL_INTERVAL_MS, true);
		GetGame().GetCallqueue().CallLater(SweepHolds, HOLD_SWEEP_INTERVAL_MS, true);

		Log(1, string.Format("Ready. downedPolicy=%1 rejoinPolicy=%2 hold=%3s stats=%4s kickDepleted=%5", downed, rejoin, m_iHoldSeconds, m_iStatsSeconds, m_bKickDepleted));
	}

	//------------------------------------------------------------------------------------------------
	protected DXTR_LR_ConfigFile LoadConfig()
	{
		DXTR_LR_ConfigFile cfg = new DXTR_LR_ConfigFile();

		if (FileIO.FileExists(m_sConfigPath))
		{
			if (!cfg.LoadFromFile(m_sConfigPath))
			{
				Print(string.Format("[DXTR_LimitedRespawn] Could not read %1. Using built-in defaults.", m_sConfigPath), LogLevel.ERROR);
				cfg = new DXTR_LR_ConfigFile();
			}
		}
		else
		{
			FileIO.MakeDirectory(CONFIG_DIR);
			cfg.Pack();
			if (cfg.SaveToFile(m_sConfigPath))
				Print(string.Format("[DXTR_LimitedRespawn] Wrote default config to %1", m_sConfigPath), LogLevel.NORMAL);
			else
				Print(string.Format("[DXTR_LimitedRespawn] Could not write default config to %1", m_sConfigPath), LogLevel.ERROR);
		}

		return cfg;
	}

	//------------------------------------------------------------------------------------------------
	// Rule format: KEY:mode:slots:value
	protected void ParseRule(string rule, array<string> playableKeys)
	{
		array<string> parts = {};
		rule.Split(":", parts, false);

		if (parts.Count() != 4)
		{
			Log(0, string.Format("Ignored rule '%1'. Expected KEY:mode:slots:value", rule), LogLevel.WARNING);
			return;
		}

		string key = parts[0].Trim();
		string modeStr = parts[1].Trim();
		modeStr.ToLower();
		int slots = parts[2].Trim().ToInt();
		int value = parts[3].Trim().ToInt();

		if (!playableKeys.Contains(key))
		{
			Log(0, string.Format("Ignored rule '%1'. '%2' is not a playable faction in this scenario.", rule, key), LogLevel.WARNING);
			return;
		}

		DXTR_ELRMode mode;
		if (modeStr == "perplayer")
			mode = DXTR_ELRMode.PER_PLAYER;
		else if (modeStr == "shared")
			mode = DXTR_ELRMode.SHARED;
		else
		{
			Log(0, string.Format("Ignored rule '%1'. Mode must be perPlayer or shared.", rule), LogLevel.WARNING);
			return;
		}

		if (slots < 1 || value < 1)
		{
			Log(0, string.Format("Ignored rule '%1'. Slots and value must be 1 or more.", rule), LogLevel.WARNING);
			return;
		}

		DXTR_LR_FactionState st = new DXTR_LR_FactionState();
		st.m_sKey = key;
		st.m_eMode = mode;
		st.m_iSlots = slots;
		st.m_iValue = value;
		st.m_iPool = value;
		m_mStates.Set(key, st);

		Log(1, string.Format("Limited faction %1: mode=%2 slots=%3 value=%4", key, modeStr, slots, value));
	}

	//------------------------------------------------------------------------------------------------
	// EVENTS
	//------------------------------------------------------------------------------------------------
	protected void OnLRPlayerRegistered(int playerId)
	{
		// Identity bookkeeping must not wait for Initialise(): in Workbench the host registers before it runs
		TryRegister(playerId, 0);
	}

	//------------------------------------------------------------------------------------------------
	// The identity ID can be empty for a moment (or for good when the player is offline or the backend is unreachable).
	// Retry for a few seconds, then fall back to a key that lasts only for this connection.
	protected void TryRegister(int playerId, int attempt)
	{
		// One registration attempt per player at a time (the event and the startup backfill can both call this)
		if (attempt == 0 && m_mRegistering.Contains(playerId))
			return;

		if (!GetGame().GetPlayerManager().IsPlayerConnected(playerId))
		{
			m_mRegistering.Remove(playerId);
			return;
		}

		string identity = GetIdentityKey(playerId);
		if (identity.IsEmpty() && attempt < IDENTITY_RETRIES)
		{
			m_mRegistering.Set(playerId, true);
			GetGame().GetCallqueue().CallLater(TryRegister, 1000, false, playerId, attempt + 1);
			return;
		}

		m_mRegistering.Remove(playerId);

		if (identity.IsEmpty())
		{
			identity = SESSION_KEY_PREFIX + playerId.ToString();
			Log(0, string.Format("No identity ID for player %1 after %2 tries. Using a session key (%3): reconnecting resets this player's record.", playerId, IDENTITY_RETRIES, identity), LogLevel.WARNING);
		}

		m_mPlayerIdentity.Set(playerId, identity);
		Log(2, string.Format("Registered %1", SCR_PlayerIdentityUtils.GetPlayerLogInfo(playerId)));

		if (!m_bReady || IsExempt(playerId))
			return;

		// Reconnect: reattach any existing records to this connection and end the hold
		bool depletedSomewhere = false;
		foreach (string key, DXTR_LR_FactionState st : m_mStates)
		{
			DXTR_LR_PlayerRecord rec = st.GetRecord(identity);
			if (!rec)
				continue;

			rec.m_iPlayerId = playerId;
			rec.m_fHoldExpiryMs = 0;

			if (rec.m_bDepleted)
				depletedSomewhere = true;
		}

		if (depletedSomewhere && !m_bRejoinIfSlotFree)
		{
			Log(1, string.Format("Locked out at connect (no plays left): %1", SCR_PlayerIdentityUtils.GetPlayerLogInfo(playerId)));
			SendHint(playerId, "You have used all your lives for this match. You are being returned to the server list.", "OUT OF LIVES", 8);
			ScheduleKick(playerId, identity, 8);
		}
	}

	//------------------------------------------------------------------------------------------------
	// Called from the modded SCR_BaseGameMode.CanPlayerSpawn_S
	bool CanPlayerSpawn(int playerId)
	{
		if (!m_bReady || IsExempt(playerId))
			return true;

		DXTR_LR_FactionState st;
		DXTR_LR_PlayerRecord rec;
		string identity;
		if (!ResolveContext(playerId, st, identity, rec))
			return true;

		// Used up in an earlier allotment
		if (rec && rec.m_bDepleted)
		{
			if (!m_bRejoinIfSlotFree)
			{
				ScheduleKick(playerId, identity, 3);
				return false;
			}

			// Allowed back only if a slot is open (we cannot see the server queue, so an open slot is the signal)
			if (st.CountSlotHolders() >= st.m_iSlots)
			{
				NotifyDenied(playerId, "You have no plays left, and no slot is open. You may rejoin only when a slot is free.");
				return false;
			}
			return true;
		}

		// Slot cap: a new spawner must find a free slot
		bool holdsSlot = (rec && rec.m_bHoldsSlot);
		if (!holdsSlot && st.CountSlotHolders() >= st.m_iSlots)
		{
			NotifyDenied(playerId, string.Format("All %1 slots for this faction are in use. You can deploy when one opens.", st.m_iSlots));
			return false;
		}

		// Anything left to spend?
		if (st.m_eMode == DXTR_ELRMode.PER_PLAYER)
		{
			if (rec && rec.m_iPlaysUsed >= st.m_iValue && !rec.m_bFreeRespawn)
			{
				ForceDepleted(st, rec, playerId, identity);
				return false;
			}
		}
		else
		{
			if (st.m_iPool <= 0 && !(rec && rec.m_bFreeRespawn))
			{
				if (rec)
					ForceDepleted(st, rec, playerId, identity);
				else
					ScheduleKick(playerId, identity, 3);
				return false;
			}
		}

		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnLRPlayerSpawned(int playerId, IEntity playerEntity)
	{
		if (!m_bReady || IsExempt(playerId))
			return;

		DXTR_LR_FactionState st;
		DXTR_LR_PlayerRecord rec;
		string identity;
		if (!ResolveContext(playerId, st, identity, rec))
			return;

		float now = GetGame().GetWorld().GetWorldTime();

		if (!rec)
		{
			rec = new DXTR_LR_PlayerRecord();
			rec.m_sIdentity = identity;
			st.m_mRecords.Set(identity, rec);
		}

		rec.m_iPlayerId = playerId;
		rec.m_fHoldExpiryMs = 0;
		rec.m_iMissingPolls = 0;

		// Coming back from depleted under the ifSlotFree policy starts a fresh allotment
		if (rec.m_bDepleted)
		{
			rec.m_bDepleted = false;
			rec.m_iPlaysUsed = 0;
			rec.m_bNoticeShown = false;
			Log(1, string.Format("%1 drew a new allotment (%2 so far)", SCR_PlayerIdentityUtils.GetPlayerLogInfo(playerId), rec.m_iAllotmentsDrawn + 1));
		}

		if (rec.m_iAllotmentsDrawn == 0)
			rec.m_iAllotmentsDrawn = 1;
		else if (rec.m_iPlaysUsed == 0)
			rec.m_iAllotmentsDrawn++;

		if (rec.m_iPlaysUsed == 0)
			rec.m_fSpawnTimeMs = now;

		// Charge, unless this is the free respawn that follows a reconnect inside the hold
		if (rec.m_bFreeRespawn)
		{
			rec.m_bFreeRespawn = false;
			Log(1, string.Format("%1 respawned after a reconnect inside the hold. Not charged.", SCR_PlayerIdentityUtils.GetPlayerLogInfo(playerId)));
		}
		else
		{
			rec.m_iPlaysUsed++;

			if (st.m_eMode == DXTR_ELRMode.SHARED)
			{
				if (st.m_iPool > 0)
					st.m_iPool--;
				else
					Log(0, string.Format("Spawn with an empty pool for %1. Is the spawn gate (modded SCR_BaseGameMode) loaded?", st.m_sKey), LogLevel.WARNING);
			}
		}

		rec.m_bHoldsSlot = true;
		rec.m_bLifeActive = true;

		Log(1, string.Format("SPAWN %1 faction=%2 plays=%3/%4 pool=%5 slots=%6/%7 key=%8", SCR_PlayerIdentityUtils.GetPlayerLogInfo(playerId), st.m_sKey, rec.m_iPlaysUsed, st.m_iValue, st.m_iPool, st.CountSlotHolders(), st.m_iSlots, identity));

		ShowSpawnHint(playerId, st, rec);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnLRPlayerDisconnected(int playerId, KickCauseCode cause = KickCauseCode.NONE, int timeout = 0)
	{
		string identity;
		if (!m_mPlayerIdentity.Find(playerId, identity))
			return;

		float now = GetGame().GetWorld().GetWorldTime();

		foreach (string key, DXTR_LR_FactionState st : m_mStates)
		{
			DXTR_LR_PlayerRecord rec = st.GetRecord(identity);
			if (!rec || rec.m_iPlayerId != playerId)
				continue;

			// Disconnecting while downed or dead counts as a loss
			if (rec.m_bLifeActive && IsLifeLost(playerId))
			{
				Log(1, string.Format("DISCONNECT while downed or dead: %1", SCR_PlayerIdentityUtils.GetPlayerLogInfo(playerId)));
				OnLifeLost(st, rec);
			}

			rec.m_iPlayerId = -1;

			if (rec.m_bDepleted)
			{
				rec.m_bHoldsSlot = false;
			}
			else if (rec.m_bHoldsSlot)
			{
				// Hold the slot; a respawn inside the hold is free because the life was already charged
				rec.m_fHoldExpiryMs = now + (m_iHoldSeconds * 1000);
				rec.m_bFreeRespawn = rec.m_bLifeActive;
				rec.m_bLifeActive = false;
				Log(1, string.Format("HOLD started (%1s) for %2", m_iHoldSeconds, identity));
			}
		}

		// Session keys are only meaningful for this connection, and player IDs can be reused
		if (identity.IndexOf(SESSION_KEY_PREFIX) == 0)
		{
			foreach (string sessionKey, DXTR_LR_FactionState sessionState : m_mStates)
				sessionState.m_mRecords.Remove(identity);
		}

		m_mPlayerIdentity.Remove(playerId);
		m_mKickScheduled.Remove(playerId);
		m_mLastDenyNoticeMs.Remove(playerId);
		m_mRegistering.Remove(playerId);
	}

	//------------------------------------------------------------------------------------------------
	// POLLING
	//------------------------------------------------------------------------------------------------
	protected void PollLifeStates()
	{
		foreach (string key, DXTR_LR_FactionState st : m_mStates)
		{
			foreach (string id, DXTR_LR_PlayerRecord rec : st.m_mRecords)
			{
				if (!rec.m_bLifeActive || rec.m_iPlayerId < 0)
					continue;

				IEntity ent = GetGame().GetPlayerManager().GetPlayerControlledEntity(rec.m_iPlayerId);
				if (!ent)
				{
					rec.m_iMissingPolls++;
					if (rec.m_iMissingPolls >= MISSING_POLLS_BEFORE_LOSS)
						OnLifeLost(st, rec);
					continue;
				}

				rec.m_iMissingPolls = 0;
				if (IsLifeLost(rec.m_iPlayerId))
					OnLifeLost(st, rec);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void SweepHolds()
	{
		float now = GetGame().GetWorld().GetWorldTime();

		foreach (string key, DXTR_LR_FactionState st : m_mStates)
		{
			foreach (string id, DXTR_LR_PlayerRecord rec : st.m_mRecords)
			{
				if (rec.m_fHoldExpiryMs <= 0 || now < rec.m_fHoldExpiryMs)
					continue;

				rec.m_fHoldExpiryMs = 0;
				rec.m_bHoldsSlot = false;
				rec.m_bFreeRespawn = false;
				Log(1, string.Format("HOLD expired for %1 in %2. Slot released.", id, key));
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	// LOSS HANDLING
	//------------------------------------------------------------------------------------------------
	protected bool IsLifeLost(int playerId)
	{
		IEntity ent = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		if (!ent)
			return false;

		SCR_CharacterControllerComponent controller = SCR_CharacterControllerComponent.Cast(ent.FindComponent(SCR_CharacterControllerComponent));
		if (!controller)
			return false;

		ECharacterLifeState lifeState = controller.GetLifeState();
		if (lifeState == ECharacterLifeState.DEAD)
			return true;

		return (m_bDownedCountsAsLoss && lifeState == ECharacterLifeState.INCAPACITATED);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnLifeLost(DXTR_LR_FactionState st, DXTR_LR_PlayerRecord rec)
	{
		rec.m_bLifeActive = false;
		rec.m_iMissingPolls = 0;

		bool isOut;
		if (st.m_eMode == DXTR_ELRMode.PER_PLAYER)
			isOut = (rec.m_iPlaysUsed >= st.m_iValue);
		else
			isOut = (st.m_iPool <= 0);

		Log(1, string.Format("LOSS %1 faction=%2 plays=%3/%4 pool=%5 out=%6", rec.m_sIdentity, st.m_sKey, rec.m_iPlaysUsed, st.m_iValue, st.m_iPool, isOut));

		if (!isOut)
			return;

		int playerId = rec.m_iPlayerId;
		rec.m_bDepleted = true;
		rec.m_bHoldsSlot = false;
		rec.m_fHoldExpiryMs = 0;

		if (playerId < 0)
			return;

		float now = GetGame().GetWorld().GetWorldTime();
		int survivedSeconds = Math.Round((now - rec.m_fSpawnTimeMs) / 1000.0);

		string msg;
		if (st.m_eMode == DXTR_ELRMode.PER_PLAYER)
			msg = string.Format("You are out of lives.\nTime survived: %1\nPlays used: %2\n\nYou are being returned to the server list.", FormatTime(survivedSeconds), rec.m_iPlaysUsed);
		else
			msg = string.Format("Your faction has no lives left.\nTime survived: %1\n\nYou are being returned to the server list.", FormatTime(survivedSeconds));

		SendHint(playerId, msg, "ELIMINATED", m_iStatsSeconds);
		ScheduleKick(playerId, rec.m_sIdentity, m_iStatsSeconds);
	}

	//------------------------------------------------------------------------------------------------
	// Used when the spawn gate finds a player with nothing left to spend
	protected void ForceDepleted(DXTR_LR_FactionState st, DXTR_LR_PlayerRecord rec, int playerId, string identity)
	{
		if (rec.m_bDepleted)
		{
			ScheduleKick(playerId, identity, 3);
			return;
		}

		rec.m_bDepleted = true;
		rec.m_bHoldsSlot = false;
		SendHint(playerId, "You are out of lives for this match. You are being returned to the server list.", "ELIMINATED", 8);
		ScheduleKick(playerId, identity, 8);
	}

	//------------------------------------------------------------------------------------------------
	protected void ScheduleKick(int playerId, string identity, int delaySeconds)
	{
		bool already;
		if (m_mKickScheduled.Find(playerId, already) && already)
			return;

		m_mKickScheduled.Set(playerId, true);
		GetGame().GetCallqueue().CallLater(KickNow, delaySeconds * 1000, false, playerId, identity);
	}

	//------------------------------------------------------------------------------------------------
	protected void KickNow(int playerId, string identity)
	{
		// Keep the "kick scheduled" flag for a while so a player who cannot be kicked (the Workbench host)
		// does not trigger a new kick on every spawn attempt
		GetGame().GetCallqueue().CallLater(ClearKickFlag, 30000, false, playerId);

		PlayerManager pm = GetGame().GetPlayerManager();
		if (!pm.IsPlayerConnected(playerId))
			return;

		// Player IDs can be reused: only kick the identity this was scheduled for
		string current;
		if (!m_mPlayerIdentity.Find(playerId, current) || current != identity)
			return;

		if (!m_bKickDepleted)
		{
			Log(1, string.Format("KICK suppressed (kickDepleted=false): %1", SCR_PlayerIdentityUtils.GetPlayerLogInfo(playerId)));
			return;
		}

		Log(1, string.Format("KICK %1", SCR_PlayerIdentityUtils.GetPlayerLogInfo(playerId)));
		pm.KickPlayer(playerId, PlayerManagerKickReason.KICK, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void ClearKickFlag(int playerId)
	{
		m_mKickScheduled.Remove(playerId);
	}

	//------------------------------------------------------------------------------------------------
	// MESSAGES
	//------------------------------------------------------------------------------------------------
	protected void ShowSpawnHint(int playerId, DXTR_LR_FactionState st, DXTR_LR_PlayerRecord rec)
	{
		int left;
		if (st.m_eMode == DXTR_ELRMode.PER_PLAYER)
			left = st.m_iValue - rec.m_iPlaysUsed;
		else
			left = st.m_iPool;

		if (!rec.m_bNoticeShown)
		{
			rec.m_bNoticeShown = true;
			SendHintLater(playerId, BuildRulesText(st, rec), "LIMITED LIVES", 30);
			return;
		}

		string msg;
		if (st.m_eMode == DXTR_ELRMode.PER_PLAYER)
			msg = string.Format("Plays left: %1 of %2", left, st.m_iValue);
		else
			msg = string.Format("Faction lives left: %1", left);

		if (left <= 0)
			msg = "FINAL LIFE. " + msg;

		SendHintLater(playerId, msg, "LIMITED LIVES", 6);
	}

	//------------------------------------------------------------------------------------------------
	protected string BuildRulesText(DXTR_LR_FactionState st, DXTR_LR_PlayerRecord rec)
	{
		string text;
		if (st.m_eMode == DXTR_ELRMode.PER_PLAYER)
		{
			if (st.m_iValue == 1)
				text = "This server gives you ONE life for the whole match. When you die, you are out.";
			else
				text = string.Format("This server gives you %1 plays for the whole match, this spawn included. When they are used up, you are out.", st.m_iValue);
		}
		else
		{
			text = string.Format("Your faction shares %1 lives for the whole match, first spawns included. When they run out, every death removes a player from the field. Lives left: %2.", st.m_iValue, st.m_iPool);
		}

		if (m_bDownedCountsAsLoss)
			text += "\nBeing downed counts as a death.";

		text += "\nWhen you are out, you are returned to the server list";
		if (m_bRejoinIfSlotFree)
			text += ", and may rejoin only if a slot is open.";
		else
			text += " and cannot rejoin this match.";

		return text;
	}

	//------------------------------------------------------------------------------------------------
	// Spawn hints wait a moment: right after a spawn the client's HUD and hint manager may not exist yet
	protected void SendHintLater(int playerId, string message, string title, float duration)
	{
		GetGame().GetCallqueue().CallLater(SendHint, m_iHintDelaySeconds * 1000, false, playerId, message, title, duration);
	}

	//------------------------------------------------------------------------------------------------
	// Tells a refused player why, at most once every 10 seconds (the spawn menu asks repeatedly)
	protected void NotifyDenied(int playerId, string message)
	{
		float now = GetGame().GetWorld().GetWorldTime();
		float last;
		if (m_mLastDenyNoticeMs.Find(playerId, last) && (now - last) < 10000)
			return;

		m_mLastDenyNoticeMs.Set(playerId, now);
		Log(2, string.Format("DENIED spawn for player %1: %2", playerId, message));
		SendHint(playerId, message, "CANNOT DEPLOY", 8);
	}

	//------------------------------------------------------------------------------------------------
	protected void SendHint(int playerId, string message, string title, float duration)
	{
		PlayerManager pm = GetGame().GetPlayerManager();
		if (!pm.IsPlayerConnected(playerId))
			return;

		SCR_PlayerController pc = SCR_PlayerController.Cast(pm.GetPlayerController(playerId));
		if (pc)
			pc.DXTR_ShowHint(message, title, duration);
	}

	//------------------------------------------------------------------------------------------------
	// HELPERS
	//------------------------------------------------------------------------------------------------
	// Finds the limited-faction state, identity, and record for a player. False if the player is not subject to limits.
	protected bool ResolveContext(int playerId, out DXTR_LR_FactionState st, out string identity, out DXTR_LR_PlayerRecord rec)
	{
		if (!m_mPlayerIdentity.Find(playerId, identity))
		{
			Log(2, string.Format("Player %1 not tracked: no identity recorded.", playerId));
			return false;
		}

		Faction faction = SCR_FactionManager.SGetPlayerFaction(playerId);
		if (!faction)
		{
			Log(2, string.Format("Player %1 not tracked: no faction yet.", playerId));
			return false;
		}

		if (!m_mStates.Find(faction.GetFactionKey(), st))
		{
			Log(2, string.Format("Player %1 not tracked: faction %2 has no limit rule.", playerId, faction.GetFactionKey()));
			return false;
		}

		rec = st.GetRecord(identity);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected string GetIdentityKey(int playerId)
	{
		// If this line does not compile, UUID is a wrapper class and not a string.
		// Check the UUID page in the API docs and convert it to a string here.
		string key = SCR_PlayerIdentityUtils.GetPlayerIdentityId(playerId);
		return key;
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsExempt(int playerId)
	{
		return (m_bExemptAdmins && SCR_Global.IsAdmin(playerId));
	}

	//------------------------------------------------------------------------------------------------
	protected string FormatTime(int totalSeconds)
	{
		int minutes = totalSeconds / 60;
		int seconds = totalSeconds - (minutes * 60);

		string secText = seconds.ToString();
		if (seconds < 10)
			secText = "0" + secText;

		return string.Format("%1:%2", minutes, secText);
	}

	//------------------------------------------------------------------------------------------------
	protected string FormatList(array<string> items)
	{
		string result;
		foreach (int i, string item : items)
		{
			if (i > 0)
				result += ", ";
			result += item;
		}
		return result;
	}

	//------------------------------------------------------------------------------------------------
	protected void Log(int level, string message, LogLevel logLevel = LogLevel.NORMAL)
	{
		if (m_iDebug < level)
			return;

		Print("[DXTR_LimitedRespawn] " + message, logLevel);
	}
}