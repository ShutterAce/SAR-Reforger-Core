modded class SCR_PlayerController : PlayerController
{
	[Attribute("{435E48C76065DED9}UI/ScenarioInfoHUD/DXTR_ScenarioInfoElement.layout", UIWidgets.ResourceNamePicker, "Optional HUD layout file to hide AI pop-in and world streaming on spawn.", "layout")]
	protected ResourceName m_sIntroLayoutPath;

	[Attribute("7500", UIWidgets.EditBox, "Duration (in ms) to hold full opacity before starting fade-out.", "ms")]
	protected int m_iHoldDurationMs;

	[Attribute("1.5", UIWidgets.EditBox, "Duration (in seconds) of the linear fade-out animation.", "s")]
	protected float m_fFadeDurationSec;

	protected bool m_bHasSpawnedOnce = false;
	protected Widget m_wScenarioInfoWidget = null;

	override void OnControlledEntityChanged(IEntity from, IEntity to)
	{
		super.OnControlledEntityChanged(from, to);
		
		// 1. Guard against null entities or if it already ran
		if (!to || m_bHasSpawnedOnce || m_sIntroLayoutPath.IsEmpty())
			return;

		// 2. Prevent triggering if player is currently in Game Master / Editor
		SCR_EditorManagerEntity editorManager = SCR_EditorManagerEntity.GetInstance();
		if (editorManager && editorManager.IsOpened())
			return;

		// Mark as executed for initial mission spawn
		m_bHasSpawnedOnce = true;
		
		CreateScenarioInfoWidget();
		
		if (m_wScenarioInfoWidget)
		{
			int fadeStartMs = m_iHoldDurationMs;
			int totalDismissMs = m_iHoldDurationMs + (m_fFadeDurationSec * 1000);
			
			GetGame().GetCallqueue().CallLater(StartFadeOut, fadeStartMs, false);
			GetGame().GetCallqueue().CallLater(DismissScenarioInfoWidget, totalDismissMs, false);
		}
	}

	protected void CreateScenarioInfoWidget()
	{
		if (!m_wScenarioInfoWidget && !m_sIntroLayoutPath.IsEmpty())
		{
			WorkspaceWidget workspace = GetGame().GetWorkspace();
			if (workspace)
			{
				m_wScenarioInfoWidget = workspace.CreateWidgets(m_sIntroLayoutPath);
				if (m_wScenarioInfoWidget)
				{
					m_wScenarioInfoWidget.SetZOrder(0);
					m_wScenarioInfoWidget.SetOpacity(1.0);
				}
			}
		}
	}

	protected void StartFadeOut()
	{
		if (m_wScenarioInfoWidget)
		{
			AnimateWidget.Opacity(m_wScenarioInfoWidget, 0.0, m_fFadeDurationSec);
		}
	}

	protected void DismissScenarioInfoWidget()
	{
		if (m_wScenarioInfoWidget)
		{
			AnimateWidget.StopAllAnimations(m_wScenarioInfoWidget);
			m_wScenarioInfoWidget.RemoveFromHierarchy();
			m_wScenarioInfoWidget = null;
		}
	}

	bool IsInitialInfil()
	{
		return !m_bHasSpawnedOnce;
	}
}