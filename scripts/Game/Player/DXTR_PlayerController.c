modded class SCR_PlayerController : PlayerController
{
	[Attribute("{435E48C76065DED9}UI/ScenarioInfoHUD/DXTR_ScenarioInfoElement.layout", UIWidgets.ResourceNamePicker, "Optional HUD layout file to hide AI pop-in and world streaming on spawn.", "layout")]
	protected ResourceName m_sIntroLayoutPath;

	[Attribute("7500", UIWidgets.EditBox, "Duration (in ms) to hold full opacity before starting fade-out.", "ms")]
	protected int m_iHoldDurationMs;

	[Attribute("1.5", UIWidgets.EditBox, "Duration (in seconds) of the linear fade-out animation.", "s")]
	protected float m_fFadeDurationSec;

	[Attribute("false", UIWidgets.CheckBox, "Also show the cover screen when the player respawns (a new character after the previous one died)")]
	protected bool m_bShowOnRespawn;

	protected bool m_bHasSpawnedOnce = false;
	protected Widget m_wScenarioInfoWidget = null;
	protected float m_fActiveFadeSec = 0;

	//------------------------------------------------------------------------------------------------
	override void OnControlledEntityChanged(IEntity from, IEntity to)
	{
		super.OnControlledEntityChanged(from, to);

		// 0. The server holds a controller instance for EVERY player. On a listen server / Workbench host
		// this would otherwise show the cover on the host's screen for each remote player's spawn.
		if (this != GetGame().GetPlayerController())
			return;

		// 1. Nothing to show without a new entity or a layout
		if (!to || m_sIntroLayoutPath.IsEmpty())
			return;

		// 2. Prevent triggering if player is currently in Game Master / Editor
		SCR_EditorManagerEntity editorManager = SCR_EditorManagerEntity.GetInstance();
		if (editorManager && editorManager.IsOpened())
			return;

		// Initial mission spawn
		if (!m_bHasSpawnedOnce)
		{
			m_bHasSpawnedOnce = true;
			DXTR_ShowCoverLocal();
			return;
		}

		// Respawn: only when the previous character is gone or no longer alive,
		// so leaving the editor or similar control swaps do not trigger it
		if (m_bShowOnRespawn && IsPreviousCharacterGone(from))
			DXTR_ShowCoverLocal();
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsPreviousCharacterGone(IEntity from)
	{
		if (!from)
			return true;

		ChimeraCharacter character = ChimeraCharacter.Cast(from);
		if (!character)
			return false;

		CharacterControllerComponent controller = character.GetCharacterController();
		return (!controller || controller.GetLifeState() != ECharacterLifeState.ALIVE);
	}

	//------------------------------------------------------------------------------------------------
	// Show the cover screen on any player's screen. Callable from the server (for a remote player)
	// or locally. holdMs / fadeSec of -1 use the attribute defaults. An empty layout uses the default layout.
	void DXTR_ShowCoverScreen(int holdMs = -1, float fadeSec = -1, string layout = "")
	{
		// The host's own controller is local, so call it directly; remote players get an owner-only RPC
		if (this == GetGame().GetPlayerController())
			DXTR_ShowCoverLocal(holdMs, fadeSec, layout);
		else
			Rpc(RpcDo_DXTR_ShowCoverScreen, holdMs, fadeSec, layout);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_DXTR_ShowCoverScreen(int holdMs, float fadeSec, string layout)
	{
		DXTR_ShowCoverLocal(holdMs, fadeSec, layout);
	}

	//------------------------------------------------------------------------------------------------
	// Shows the cover on THIS machine, holds it, fades it, and removes it.
	// Calling it while a cover is showing restarts it cleanly.
	protected void DXTR_ShowCoverLocal(int holdMs = -1, float fadeSec = -1, string layout = "")
	{
		if (holdMs < 0)
			holdMs = m_iHoldDurationMs;
		if (fadeSec < 0)
			fadeSec = m_fFadeDurationSec;

		ResourceName layoutPath = m_sIntroLayoutPath;
		if (!layout.IsEmpty())
			layoutPath = layout;

		if (layoutPath.IsEmpty())
			return;

		// Clear any cover that is still showing, together with its pending timers
		DismissScenarioInfoWidget();

		CreateScenarioInfoWidget(layoutPath);
		if (!m_wScenarioInfoWidget)
			return;

		m_fActiveFadeSec = fadeSec;
		int totalDismissMs = holdMs + (int)(fadeSec * 1000);

		GetGame().GetCallqueue().CallLater(StartFadeOut, holdMs, false);
		GetGame().GetCallqueue().CallLater(DismissScenarioInfoWidget, totalDismissMs, false);
	}

	//------------------------------------------------------------------------------------------------
	protected void CreateScenarioInfoWidget(ResourceName layoutPath)
	{
		if (!m_wScenarioInfoWidget && !layoutPath.IsEmpty())
		{
			WorkspaceWidget workspace = GetGame().GetWorkspace();
			if (workspace)
			{
				m_wScenarioInfoWidget = workspace.CreateWidgets(layoutPath);
				if (m_wScenarioInfoWidget)
				{
					m_wScenarioInfoWidget.SetZOrder(0);
					m_wScenarioInfoWidget.SetOpacity(1.0);
				}
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void StartFadeOut()
	{
		if (m_wScenarioInfoWidget)
			AnimateWidget.Opacity(m_wScenarioInfoWidget, 0.0, m_fActiveFadeSec);
	}

	//------------------------------------------------------------------------------------------------
	protected void DismissScenarioInfoWidget()
	{
		// Clear any still-pending timers (harmless if already fired)
		GetGame().GetCallqueue().Remove(StartFadeOut);
		GetGame().GetCallqueue().Remove(DismissScenarioInfoWidget);

		if (m_wScenarioInfoWidget)
		{
			AnimateWidget.StopAllAnimations(m_wScenarioInfoWidget);
			m_wScenarioInfoWidget.RemoveFromHierarchy();
			m_wScenarioInfoWidget = null;
		}
	}

	//------------------------------------------------------------------------------------------------
	bool IsInitialInfil()
	{
		return !m_bHasSpawnedOnce;
	}

	//------------------------------------------------------------------------------------------------
	// DXTR: targeted hint delivery (used by DXTR_DressCodeCheckComponent). Call from the server.
	void DXTR_ShowHint(string message, string title, float duration)
	{
		// The host's own controller is local, so call it directly; remote players get an owner-only RPC
		if (this == GetGame().GetPlayerController())
			RpcDo_DXTR_ShowHint(message, title, duration);
		else
			Rpc(RpcDo_DXTR_ShowHint, message, title, duration);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_DXTR_ShowHint(string message, string title, float duration)
	{
		DXTR_TryShowHint(message, title, duration, 0);
	}

	//------------------------------------------------------------------------------------------------
	// The hint manager may not exist yet right after a spawn or join. Retry for up to 10 seconds.
	protected void DXTR_TryShowHint(string message, string title, float duration, int attempt)
	{
		SCR_HintManagerComponent hintMgr = SCR_HintManagerComponent.GetInstance();
		if (hintMgr)
		{
			hintMgr.ShowCustomHint(message, title, duration, false, EFieldManualEntryId.NONE, true);
			return;
		}

		if (attempt < 20)
			GetGame().GetCallqueue().CallLater(DXTR_TryShowHint, 500, false, message, title, duration, attempt + 1);
	}
}
