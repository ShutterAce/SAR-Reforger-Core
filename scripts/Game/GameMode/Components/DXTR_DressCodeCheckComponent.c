[ComponentEditorProps(category: "GameScripted/GameMode", description: "Enforces dress code requirements with a countdown warning timer, penalizing violators with a forced respawn.")]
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

	[Attribute("5", UIWidgets.EditBox, "Check interval in seconds.")]
	protected int m_iCheckIntervalSeconds;

	[Attribute("DRESS CODE VIOLATION: Put on required clothing or you will be force-respawned!", UIWidgets.EditBox, "Warning text displayed in hint popup.")]
	protected string m_sWarningText;

	[Attribute("0", UIWidgets.ComboBox, "Select penalty action upon timer expiration.", enums: ParamEnumArray.FromEnum(EDXTRDressCodePenalty))]
	protected EDXTRDressCodePenalty m_ePenaltyAction;

	protected ref map<int, int> m_mPlayerTimerMap = new map<int, int>();

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		// Run logic on server/host only
		if (Replication.IsServer())
		{
			Print("[DXTR_Dress_Code] *** Component Initialized on Server! ***", LogLevel.WARNING);
			Print(string.Format("[DXTR_Dress_Code_Config] Require Pants: %1 | Require Shirt: %2 | Grace: %3s | Interval: %4s", m_bRequirePants, m_bRequireShirt, m_iGracePeriodSeconds, m_iCheckIntervalSeconds), LogLevel.NORMAL);

			SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
			if (gameMode)
			{
				gameMode.GetOnPlayerSpawned().Insert(OnPlayerSpawned);
				Print("[DXTR_Dress_Code] Successfully inserted OnPlayerSpawned callback listener.", LogLevel.NORMAL);
			}
			else
			{
				Print("[DXTR_Dress_Code ERROR] Could not cast GetGameMode() to SCR_BaseGameMode!", LogLevel.ERROR);
			}

			// Start periodic monitoring loop
			GetGame().GetCallqueue().CallLater(MonitorPlayersDressCode, m_iCheckIntervalSeconds * 1000, true);
			Print(string.Format("[DXTR_Dress_Code] CallQueue timer scheduled every %1 seconds.", m_iCheckIntervalSeconds), LogLevel.NORMAL);
		}
	}

	protected void OnPlayerSpawned(int playerId, IEntity controlledEntity)
	{
		Print(string.Format("[DXTR_Dress_Code] EVENT: PlayerID %1 spawned in world. Initializing grace timer to %2s.", playerId, m_iGracePeriodSeconds), LogLevel.WARNING);
		m_mPlayerTimerMap.Set(playerId, m_iGracePeriodSeconds);
	}

	override void OnPlayerDisconnected(int playerId, KickCauseCode cause, int timeout)
	{
		super.OnPlayerDisconnected(playerId, cause, timeout);
		Print(string.Format("[DXTR_Dress_Code] EVENT: PlayerID %1 disconnected. Removing from timer map.", playerId), LogLevel.NORMAL);
		m_mPlayerTimerMap.Remove(playerId);
	}

	protected void MonitorPlayersDressCode()
	{
		PlayerManager playerMgr = GetGame().GetPlayerManager();
		if (!playerMgr)
		{
			Print("[DXTR_Dress_Code_ERROR] PlayerManager instance is NULL!", LogLevel.ERROR);
			return;
		}

		array<int> playerIds = {};
		playerMgr.GetPlayers(playerIds);

		if (playerIds.IsEmpty())
		{
			// Server running with no players connected
			return;
		}

		Print(string.Format("[DXTR_Dress_Code_TICK] Evaluating %1 connected player(s)...", playerIds.Count()), LogLevel.VERBOSE);

		foreach (int playerId : playerIds)
		{
			IEntity playerEntity = playerMgr.GetPlayerControlledEntity(playerId);
			if (!playerEntity)
			{
				Print(string.Format("[DXTR_Dress_Code_TICK] PlayerID %1 has NO controlled entity (in lobby / deploy menu). Skipping.", playerId), LogLevel.VERBOSE);
				continue;
			}

			// Ignore dead characters in spectate/deploy screen
			SCR_CharacterDamageManagerComponent damageMgr = SCR_CharacterDamageManagerComponent.Cast(playerEntity.FindComponent(SCR_CharacterDamageManagerComponent));
			if (damageMgr && damageMgr.GetState() == EDamageState.DESTROYED)
			{
				Print(string.Format("[DXTR_Dress_Code_TICK] PlayerID %1 entity is DESTROYED/DEAD. Cleaning up timer entry.", playerId), LogLevel.VERBOSE);
				m_mPlayerTimerMap.Remove(playerId);
				continue;
			}

			bool meetsRequirements = ValidateEquipmentRequirements(playerEntity);

			if (meetsRequirements)
			{
				Print(string.Format("[DXTR_Dress_Code_TICK] PlayerID %1 meets dress code requirements. Timer reset to %2s.", playerId, m_iGracePeriodSeconds), LogLevel.VERBOSE);
				m_mPlayerTimerMap.Set(playerId, m_iGracePeriodSeconds);
			}
			else
			{
				int remainingSeconds = m_iGracePeriodSeconds;
				if (m_mPlayerTimerMap.Contains(playerId))
				{
					remainingSeconds = m_mPlayerTimerMap.Get(playerId) - m_iCheckIntervalSeconds;
				}

				m_mPlayerTimerMap.Set(playerId, remainingSeconds);

				Print(string.Format("[DXTR_Dress_Code_WARNING] PlayerID %1 UNIFORM VIOLATION DETECTED! Time remaining: %2s", playerId, remainingSeconds), LogLevel.WARNING);

				if (remainingSeconds <= 0)
				{
					ApplyPenalty(playerId, playerEntity);
				}
				else
				{
					string msg = string.Format("%1\nTime remaining: %2s", m_sWarningText, remainingSeconds);
					
					// Dispatch RPC to remote clients
					Rpc(RpcAsk_ShowDressCodeHint, playerId, msg);
					
					// Also invoke directly if server host has a local player controller (Workbench / Listen host)
					if (GetGame().GetPlayerController())
					{
						ShowHintLocal(playerId, msg);
					}
				}
			}
		}
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcAsk_ShowDressCodeHint(int targetPlayerId, string message)
	{
		ShowHintLocal(targetPlayerId, message);
	}

	protected void ShowHintLocal(int targetPlayerId, string message)
	{
		PlayerController localPC = GetGame().GetPlayerController();
		if (!localPC || localPC.GetPlayerId() != targetPlayerId)
			return;

		SCR_HintManagerComponent hintMgr = SCR_HintManagerComponent.GetInstance();
		if (hintMgr)
		{
			hintMgr.ShowCustomHint(message, "UNIFORM WARNING", 4.0, false, EFieldManualEntryId.NONE, true);
		}
	}

	protected bool ValidateEquipmentRequirements(IEntity character)
	{
		SCR_EquipedLoadoutStorageComponent loadoutStorage = SCR_EquipedLoadoutStorageComponent.Cast(character.FindComponent(SCR_EquipedLoadoutStorageComponent));
		if (!loadoutStorage)
		{
			Print("[DXTR_Dress_Code_ERROR] Character missing SCR_EquipedLoadoutStorageComponent!", LogLevel.ERROR);
			return true;
		}

		bool hasPants = false;
		bool hasShirt = false;

		// Check clothing slots via LoadoutAreaType
		IEntity pants = loadoutStorage.GetClothFromArea(LoadoutPantsArea);
		if (pants)
			hasPants = true;

		IEntity jacket = loadoutStorage.GetClothFromArea(LoadoutJacketArea);
		if (jacket)
			hasShirt = true;

		Print(string.Format("[DXTR_Dress_Code_EVAL] Required Pants: %1 (Has: %2) | Required Shirt: %3 (Has: %4)", m_bRequirePants, hasPants, m_bRequireShirt, hasShirt), LogLevel.VERBOSE);

		if (m_bRequirePants && !hasPants)
			return false;

		if (m_bRequireShirt && !hasShirt)
			return false;

		return true;
	}

	protected void ApplyPenalty(int playerId, IEntity character)
	{
		m_mPlayerTimerMap.Remove(playerId);

		if (m_ePenaltyAction == EDXTRDressCodePenalty.KILL)
		{
			if (character)
			{
				SCR_CharacterDamageManagerComponent damageMgr = SCR_CharacterDamageManagerComponent.Cast(character.FindComponent(SCR_CharacterDamageManagerComponent));
				if (damageMgr && damageMgr.GetState() != EDamageState.DESTROYED)
				{
					damageMgr.Kill(Instigator.CreateInstigator(null));
					Print(string.Format("[DXTR_Dress_Code_PENALTY] Force-killed PlayerID %1 for uniform violation.", playerId), LogLevel.WARNING);
				}
			}
		}
		else if (m_ePenaltyAction == EDXTRDressCodePenalty.KICK)
		{
			PlayerManager playerMgr = GetGame().GetPlayerManager();
			if (playerMgr)
			{
				playerMgr.KickPlayer(playerId, 0, 0);
				Print(string.Format("[DXTR_Dress_Code_PENALTY] Kicked PlayerID %1 for uniform violation.", playerId), LogLevel.WARNING);
			}
		}
	}
}