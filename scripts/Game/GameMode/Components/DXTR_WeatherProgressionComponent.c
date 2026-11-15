[ComponentEditorProps(category: "DXTR/Environment", description: "Repeats Fog -> Cloudy -> Rainy daily based on in-game clock across multi-day operations.")]
class DXTR_WeatherProgressionComponentClass : SCR_BaseGameModeComponentClass
{
}

class DXTR_WeatherProgressionComponent : SCR_BaseGameModeComponent
{
	[Attribute("5", UIWidgets.Slider, "Starting Hour (0-23)", "0 23 1")]
	protected int m_iStartHour;

	[Attribute("0", UIWidgets.Slider, "Starting Minute (0-59)", "0 59 1")]
	protected int m_iStartMinute;

	[Attribute("15.0", UIWidgets.EditBox, "Constant wind speed in m/s.")]
	protected float m_fWindSpeed;

	[Attribute("225.0", UIWidgets.EditBox, "Wind direction in degrees (0-360).")]
	protected float m_fWindDirection;

	[Attribute("5", UIWidgets.Slider, "Hour when Dense Fog begins (0-23)", "0 23 1")]
	protected int m_iFogStartHour;

	[Attribute("8", UIWidgets.Slider, "Hour when Cloudy begins (0-23)", "0 23 1")]
	protected int m_iCloudyStartHour;

	[Attribute("14", UIWidgets.Slider, "Hour when Rainy begins (0-23)", "0 23 1")]
	protected int m_iRainyStartHour;

	[Attribute("300", UIWidgets.EditBox, "Blend duration in seconds for weather transitions.")]
	protected float m_fTransitionBlendSeconds;

	protected string m_sCurrentActiveState = "";

	protected TimeAndWeatherManagerEntity GetWeatherManager()
	{
		ChimeraWorld world = ChimeraWorld.CastFrom(GetGame().GetWorld());
		if (!world)
			return null;

		return world.GetTimeAndWeatherManager();
	}

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		if (!Replication.IsServer())
			return;

		GetGame().GetCallqueue().CallLater(InitializeWeatherSequence, 1000, false);
	}

	protected void InitializeWeatherSequence()
	{
		TimeAndWeatherManagerEntity weatherMgr = GetWeatherManager();
		if (!weatherMgr)
			return;

		// Set initial mission clock (24-hour float) and lock constant wind
		float startTime24 = m_iStartHour + (m_iStartMinute / 60.0);
		weatherMgr.SetTimeOfTheDay(startTime24, true);
		weatherMgr.SetWindSpeedOverride(true, m_fWindSpeed);
		weatherMgr.SetWindDirectionOverride(true, m_fWindDirection);

		// Evaluate immediately with 0s blend
		EvaluateWeatherForCurrentHour(0.0);

		// Poll the in-game clock every 60 seconds indefinitely
		GetGame().GetCallqueue().CallLater(OnWeatherPollTick, 60000, true);
	}

	protected void OnWeatherPollTick()
	{
		EvaluateWeatherForCurrentHour(m_fTransitionBlendSeconds);
	}

	protected void EvaluateWeatherForCurrentHour(float blendDuration)
	{
		TimeAndWeatherManagerEntity weatherMgr = GetWeatherManager();
		if (!weatherMgr)
			return;

		int currentHour = Math.Floor(weatherMgr.GetTimeOfTheDay());
		string targetState = "Rainy";

		if (currentHour >= m_iFogStartHour && currentHour < m_iCloudyStartHour)
		{
			targetState = "Foggy";
		}
		else if (currentHour >= m_iCloudyStartHour && currentHour < m_iRainyStartHour)
		{
			targetState = "Cloudy";
		}
		else
		{
			targetState = "Rainy";
		}

		if (targetState != m_sCurrentActiveState)
		{
			weatherMgr.ForceWeatherTo(false, targetState, blendDuration);
			m_sCurrentActiveState = targetState;
			Print(string.Format("[DXTR Weather] Hour %1:00 - Transitioning to '%2' over %3s.", currentHour, targetState, blendDuration), LogLevel.NORMAL);
		}
	}
}