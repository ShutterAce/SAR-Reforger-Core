[ComponentEditorProps(category: "GameScripted/GameMode", description: "Enforces dress code requirements with a countdown warning timer, penalizing violators with a kill or kick.")]
class DXTR_DressCodeCheckComponentClass : SCR_BaseGameModeComponentClass
{
}

enum EDXTRDressCodePenalty
{
	KILL,
	KICK
}

class DXTR_DressCodeCheckComponent : SCR_BaseGameModeComponent
{
	[Attribute("1", UIWidgets.CheckBox, "Require pants/trousers to be equipped.")]
	protected bool m_bRequirePants;

	[Attribute("0", UIWidgets.CheckBox, "Require shirt/jacket to be equipped.")]
	protected bool m_bRequireShirt;

	[Attribute("30", UIWidgets.EditBox, "Grace period in seconds given to the player before being penalized.")]
	protected int m_iGracePeriodSeconds;

	[Attribute("5", UIWidgets.EditBox, "Check interval in seconds (minimum 1).")]
	protected int m_iCheckIntervalSeconds;

	[Attribute("DRESS CODE VIOLATION: Put on required clothing or you will be penalized!", UIWidgets.EditBox, "Warning text displayed in hint popup.")]
	protected string m_sWarningText;

	[Attribute("0", UIWidgets.ComboBox, "Select penalty action upon timer expiration.", enums: ParamEnumArray.FromEnum(EDXTRDressCodePenalty))]
	protected EDXTRDressCodePenalty m_ePenaltyAction;

	[Attribute("0", UIWidgets.CheckBox, "Session admins (including the Workbench/listen-server host) are exempt from the dress code.")]
	protected bool m_bExemptAdmins;

	[Attribute("0", UIWidgets.CheckBox, "Print verbose per-tick debug logs.")]
	protected bool m_bDebugLogging;

	// playerId -> remaining grace seconds
	protected ref map<int, int> m_mPlayerTimerMap = new map<int, int>();

	protected int m_iEffectiveInterval;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		// Don't run in the World Editor, and only run on the authority
		if (!GetGame().InPlayMode() || !Replication.IsServer())
			return;

		m_iEffectiveInterval = Math.Max(1, m_iCheckIntervalSeconds);

		SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
		if (gameMode)
			gameMode.GetOnPlayerSpawned().Insert(OnPlayerSpawned);
		else
			Print("[DXTR_DressCode] ERROR: Could not cast GetGameMode() to SCR_BaseGameMode!", LogLevel.ERROR);

		GetGame().GetCallqueue().CallLater(MonitorPlayersDressCode, m_iEffectiveInterval * 1000, true);

		Print(string.Format("[DXTR_DressCode] Initialized. Pants: %1 | Shirt: %2 | Grace: %3s | Interval: %4s | Penalty: %5 | ExemptAdmins: %6",
			m_bRequirePants, m_bRequireShirt, m_iGracePeriodSeconds, m_iEffectiveInterval, typename.EnumToString(EDXTRDressCodePenalty, m_ePenaltyAction), m_bExemptAdmins), LogLevel.WARNING);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		GetGame().GetCallqueue().Remove(MonitorPlayersDressCode);

		SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
		if (gameMode)
			gameMode.GetOnPlayerSpawned().Remove(OnPlayerSpawned);

		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	// Subscribed to SCR_BaseGameMode.GetOnPlayerSpawned() in OnPostInit (not an override)
	protected void OnPlayerSpawned(int playerId, IEntity controlledEntity)
	{
		m_mPlayerTimerMap.Set(playerId, m_iGracePeriodSeconds);
		DebugLog(string.Format("PlayerID %1 spawned. Grace timer set to %2s.", playerId, m_iGracePeriodSeconds));
	}

	//------------------------------------------------------------------------------------------------
	override void OnPlayerDisconnected(int playerId, KickCauseCode cause, int timeout)
	{
		super.OnPlayerDisconnected(playerId, cause, timeout);
		m_mPlayerTimerMap.Remove(playerId);
	}

	//------------------------------------------------------------------------------------------------
	protected void MonitorPlayersDressCode()
	{
		PlayerManager playerMgr = GetGame().GetPlayerManager();
		if (!playerMgr)
			return;

		array<int> playerIds = {};
		playerMgr.GetPlayers(playerIds);

		foreach (int playerId : playerIds)
		{
			if (m_bExemptAdmins && SCR_Global.IsAdmin(playerId))
			{
				DebugLog(string.Format("PlayerID %1 is an admin: exempt.", playerId));
				m_mPlayerTimerMap.Remove(playerId);
				continue;
			}

			IEntity playerEntity = playerMgr.GetPlayerControlledEntity(playerId);
			if (!playerEntity)
			{
				DebugLog(string.Format("PlayerID %1 has no controlled entity. Skipping.", playerId));
				continue; // In lobby / deploy menu
			}

			// Ignore dead characters
			SCR_CharacterDamageManagerComponent damageMgr = SCR_CharacterDamageManagerComponent.Cast(playerEntity.FindComponent(SCR_CharacterDamageManagerComponent));
			if (damageMgr && damageMgr.GetState() == EDamageState.DESTROYED)
			{
				m_mPlayerTimerMap.Remove(playerId);
				continue;
			}

			if (ValidateEquipmentRequirements(playerEntity))
			{
				DebugLog(string.Format("PlayerID %1 meets requirements.", playerId));
				m_mPlayerTimerMap.Set(playerId, m_iGracePeriodSeconds);
				continue;
			}

			// Violation: count down. Players with no entry (e.g. script reloaded mid-session) start a fresh grace period.
			int remaining;
			if (!m_mPlayerTimerMap.Find(playerId, remaining))
				remaining = m_iGracePeriodSeconds;

			remaining -= m_iEffectiveInterval;
			m_mPlayerTimerMap.Set(playerId, remaining);

			Print(string.Format("[DXTR_DressCode] PlayerID %1 violation. Time remaining: %2s", playerId, remaining), LogLevel.WARNING);

			if (remaining <= 0)
			{
				ApplyPenalty(playerId, playerEntity, damageMgr);
				continue;
			}

			SendWarning(playerMgr, playerId, remaining);
		}
	}

	//------------------------------------------------------------------------------------------------
	// Targeted delivery: goes only to the offending player via their (modded) SCR_PlayerController
	protected void SendWarning(PlayerManager playerMgr, int playerId, int remainingSeconds)
	{
		SCR_PlayerController pc = SCR_PlayerController.Cast(playerMgr.GetPlayerController(playerId));
		if (!pc)
		{
			Print(string.Format("[DXTR_DressCode] ERROR: No SCR_PlayerController for PlayerID %1, cannot show hint. Is the modded controller loaded?", playerId), LogLevel.ERROR);
			return;
		}

		string msg = string.Format("%1\nTime remaining: %2s", m_sWarningText, remainingSeconds);

		// Duration matches the check interval so the hint doesn't flicker off between ticks
		pc.DXTR_ShowHint(msg, "UNIFORM WARNING", m_iEffectiveInterval + 1);
	}

	//------------------------------------------------------------------------------------------------
	protected bool ValidateEquipmentRequirements(IEntity character)
	{
		if (!m_bRequirePants && !m_bRequireShirt)
			return true;

		SCR_EquipedLoadoutStorageComponent loadoutStorage = SCR_EquipedLoadoutStorageComponent.Cast(character.FindComponent(SCR_EquipedLoadoutStorageComponent));
		if (!loadoutStorage)
		{
			DebugLog("Character has no SCR_EquipedLoadoutStorageComponent: treated as compliant.");
			return true; // Fail open for non-standard characters
		}

		bool hasPants = loadoutStorage.GetClothFromArea(LoadoutPantsArea) != null;
		bool hasShirt = loadoutStorage.GetClothFromArea(LoadoutJacketArea) != null;
		DebugLog(string.Format("Pants required/has: %1/%2 | Shirt required/has: %3/%4", m_bRequirePants, hasPants, m_bRequireShirt, hasShirt));

		if (m_bRequirePants && !hasPants)
			return false;

		if (m_bRequireShirt && !hasShirt)
			return false;

		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void ApplyPenalty(int playerId, IEntity character, SCR_CharacterDamageManagerComponent damageMgr)
	{
		m_mPlayerTimerMap.Remove(playerId);

		switch (m_ePenaltyAction)
		{
			case EDXTRDressCodePenalty.KILL:
			{
				if (damageMgr && damageMgr.GetState() != EDamageState.DESTROYED)
				{
					damageMgr.Kill(Instigator.CreateInstigator(null));
					Print(string.Format("[DXTR_DressCode] Killed PlayerID %1 for dress code violation.", playerId), LogLevel.WARNING);
				}
				break;
			}

			case EDXTRDressCodePenalty.KICK:
			{
				PlayerManager playerMgr = GetGame().GetPlayerManager();
				if (playerMgr)
				{
					playerMgr.KickPlayer(playerId, PlayerManagerKickReason.KICK, 0);
					Print(string.Format("[DXTR_DressCode] Kicked PlayerID %1 for dress code violation.", playerId), LogLevel.WARNING);
				}
				break;
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void DebugLog(string msg)
	{
		if (m_bDebugLogging)
			Print("[DXTR_DressCode] " + msg, LogLevel.NORMAL);
	}
}
