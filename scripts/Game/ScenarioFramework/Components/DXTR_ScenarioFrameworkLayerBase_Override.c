modded class SCR_ScenarioFrameworkLayerBase
{
	// Change to false before release
	static bool s_bEnableSFDebug = false; 
	static LogLevel s_eSFLogLevel = LogLevel.NORMAL;

	override void FinishInit()
	{
		if (s_bEnableSFDebug)
		{
			Print(string.Format("[DXTR_SF_DEBUG]: FinishInit starting on Layer: '%1'", GetName()), s_eSFLogLevel);
		}
		
		super.FinishInit();
	}

	override void InitChild(SCR_ScenarioFrameworkLayerBase child)
	{
		if (s_bEnableSFDebug && child)
		{
			Print(string.Format("[DXTR_SF_DEBUG]: InitChild called for child layer: '%1' under parent: '%2'", child.GetName(), GetName()), s_eSFLogLevel);
		}

		super.InitChild(child);
	}
}