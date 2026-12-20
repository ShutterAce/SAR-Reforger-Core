[ComponentEditorProps(category: "GameMode/Components", description: "Restarts scenario or wipes progress if all players disconnect for longer than the grace period.")]
class DXTR_AutoRestartOnEmptyComponentClass : ScriptComponentClass {}

class DXTR_AutoRestartOnEmptyComponent : ScriptComponent
{
	[Attribute("1", UIWidgets.CheckBox, "Enable automatic scenario restart when the server is empty.")]
	protected bool m_bEnableAutoRestart;

	[Attribute("180", UIWidgets.EditBox, "Grace period in seconds before resetting the scenario after the last player disconnects.")]
	protected float m_fRestartDelay;

	// Delay before the welcome-back hint is sent, so the client UI exists when it arrives
	protected const int HINT_DELAY_MS = 3000;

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

			// Give the client time to finish loading its UI, then deliver the hint from the server
			GetGame().GetCallqueue().CallLater(SendRestoredHint, HINT_DELAY_MS, false, playerId, 0);
		}
	}

	// Targeted hint through the modded SCR_PlayerController. Retries briefly if the controller is not ready yet.
	protected void SendRestoredHint(int playerId, int attempt)
	{
		SCR_PlayerController pc = SCR_PlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
		if (!pc)
		{
			if (attempt < 10)
				GetGame().GetCallqueue().CallLater(SendRestoredHint, 500, false, playerId, attempt + 1);
			return;
		}

		pc.DXTR_ShowHint("Welcome back! Session progress preserved — auto-reset timer canceled.", "SESSION RESTORED", 10.0);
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