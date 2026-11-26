[ComponentEditorProps(category: "GameMode/Components", description: "Restarts scenario or wipes progress if all players disconnect for longer than the grace period.")]
class DXTR_AutoRestartOnEmptyComponentClass : ScriptComponentClass {}

class DXTR_AutoRestartOnEmptyComponent : ScriptComponent
{
	[Attribute("1", UIWidgets.CheckBox, "Enable automatic scenario restart when the server is empty.")]
	protected bool m_bEnableAutoRestart;

	[Attribute("180", UIWidgets.EditBox, "Grace period in seconds before resetting the scenario after the last player disconnects.")]
	protected float m_fRestartDelay;

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		if (!m_bEnableAutoRestart)
			return;

		if (Replication.IsServer())
		{
			SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
			if (gameMode)
			{
				gameMode.GetOnPlayerDisconnected().Insert(OnPlayerDisconnected);
				gameMode.GetOnPlayerConnected().Insert(OnPlayerConnected);
			}
		}
	}

	protected void OnPlayerDisconnected(int playerId, KickCauseCode cause = KickCauseCode.NONE, int timeout = 0)
	{
		array<int> playerIds = new array<int>();
		GetGame().GetPlayerManager().GetPlayers(playerIds);
		playerIds.RemoveItem(playerId);

		if (playerIds.IsEmpty())
		{
			GetGame().GetCallqueue().Remove(TriggerScenarioReset);
			GetGame().GetCallqueue().CallLater(TriggerScenarioReset, m_fRestartDelay * 1000, false);
			
			Print(string.Format("[DXTR_Core] Server empty. Grace period started (%1s before scenario reset).", m_fRestartDelay), LogLevel.WARNING);
		}
	}

	protected void OnPlayerConnected(int playerId)
	{
		float remainingMs = GetGame().GetCallqueue().GetRemainingTime(TriggerScenarioReset);

		if (remainingMs > 0)
		{
			GetGame().GetCallqueue().Remove(TriggerScenarioReset);
			
			int remainingSeconds = Math.Round(remainingMs / 1000.0);
			Print(string.Format("[DXTR_Core] Player %1 reconnected with %2s left. Reset canceled.", playerId, remainingSeconds), LogLevel.NORMAL);

			// Send RPC to newly joined client
			Rpc(RpcDo_QueueStartupNotice, playerId);
		}
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_QueueStartupNotice(int targetPlayerId)
	{
		PlayerController localPC = GetGame().GetPlayerController();
		if (!localPC || localPC.GetPlayerId() != targetPlayerId)
			return;

		// Repeatedly check until local UI managers exist, max 10 retries (5 seconds)
		GetGame().GetCallqueue().CallLater(TryShowNotice, 500, false, 0);
	}

	protected void TryShowNotice(int retryCount)
	{
		SCR_HintManagerComponent hintManager = SCR_HintManagerComponent.GetInstance();
		SCR_ChatComponent chat = SCR_ChatComponent.Cast(GetGame().GetPlayerController().FindComponent(SCR_ChatComponent));

		// If UI components are ready, show notification
		if (hintManager || chat)
		{
			string msg = "Welcome back! Session progress preserved — auto-reset timer canceled.";
			
			if (chat)
				chat.ShowMessage(msg);

			if (hintManager)
				hintManager.ShowCustomHint(msg, "SESSION RESTORED", 10.0);

			return;
		}

		// If UI is not ready yet and retry limit isn't reached, try again in 500ms
		if (retryCount < 10)
		{
			GetGame().GetCallqueue().CallLater(TryShowNotice, 500, false, retryCount + 1);
		}
	}

	protected void TriggerScenarioReset()
	{
		array<int> playerIds = new array<int>();
		GetGame().GetPlayerManager().GetPlayers(playerIds);

		if (!playerIds.IsEmpty())
		{
			Print("[DXTR_Core] Player present at countdown expiration. Aborting reset.", LogLevel.NORMAL);
			return;
		}

		Print("[DXTR_Core] Grace period expired without reconnect. Executing scenario reset...", LogLevel.WARNING);

		SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
		if (gameMode)
		{
			SCR_GameModeEndData endData = new SCR_GameModeEndData();
			gameMode.EndGameMode(endData);
		}
	}
}