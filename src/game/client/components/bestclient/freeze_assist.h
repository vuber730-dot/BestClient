/* Copyright © 2026 Teeclient */
#ifndef GAME_CLIENT_COMPONENTS_BESTCLIENT_FREEZE_ASSIST_H
#define GAME_CLIENT_COMPONENTS_BESTCLIENT_FREEZE_ASSIST_H

#include <base/vmath.h>
#include <game/client/component.h>
#include <game/client/ui.h>

#include <optional>

class CFreezeAssist : public CComponent
{
public:
	struct SThreat
	{
		bool m_Valid = false;
		vec2 m_IcePos = vec2(0.f, 0.f);
		float m_Dist = 1e9f;
		float m_Approach = 0.f; // positive = closing in
		int m_EscapeDir = 0; // -1 left, +1 right
	};

private:
	bool m_MenuOpen = false;
	bool m_MouseUnlocked = false;
	int m_MenuTab = 0; // 0 Avoid Freeze, 1 Hook Assist
	std::optional<vec2> m_LastUiMousePos;
	// Own menu cursor (UI coords) — updated from mouse deltas so it always moves
	vec2 m_MenuCursor = vec2(0.f, 0.f);
	vec2 m_MenuCursorMax = vec2(1.f, 1.f);

	// Avoid Freeze
	int m_AvoidDir = 0;
	float m_AvoidHoldUntil = 0.f;
	float m_AvoidCooldownUntil = 0.f;
	bool m_AvoidActive = false;
	SThreat m_LastThreat;

	// Hook Assist
	float m_HookThreatSince = -1.f;
	bool m_HookActive = false;
	bool m_HookJustReleased = false;
	bool m_ForceHookRelease = false;
	float m_HookReleasedUntil = 0.f;

	CButtonContainer m_BtnTabAvoid;
	CButtonContainer m_BtnTabHook;
	CButtonContainer m_BtnAvoid;
	CButtonContainer m_BtnHook;
	CButtonContainer m_BtnAlert;
	CButtonContainer m_BtnMarker;
	CButtonContainer m_BtnClose;
	CButtonContainer m_SlAvoidRadius;
	CButtonContainer m_SlAvoidLookahead;
	CButtonContainer m_SlAvoidMinSpeed;
	CButtonContainer m_SlAvoidHold;
	CButtonContainer m_SlAvoidCooldown;
	CButtonContainer m_SlHookRadius;
	CButtonContainer m_SlHookHold;
	CButtonContainer m_SlHookPull;
	CButtonContainer m_SlOpacity;

	bool IsFreezeTile(int Tile) const;
	SThreat EvaluateThreat(vec2 Pos, vec2 Vel, float Radius, float LookaheadTicks) const;
	void ModuleAvoidFreeze(vec2 Pos, vec2 Vel, bool AlreadyFrozen);
	void ModuleHookAssist(vec2 Pos, vec2 Vel, bool HookHeld, bool AlreadyFrozen);
	void ApplyAvoid(vec2 Pos, vec2 Vel, bool AlreadyFrozen);
	void ApplyAssists();
	void SetMenuOpen(bool Open);
	void RenderMenu(const CUIRect &Screen);
	void RenderAlert(const CUIRect &Screen, float Alpha) const;
	void RenderThreatMarker() const;

public:
	int Sizeof() const override { return sizeof(*this); }
	void OnReset() override;
	void OnRelease() override;
	void OnUpdate() override;
	void OnRender() override;
	bool OnInput(const IInput::CEvent &Event) override;
	bool OnCursorMove(float x, float y, IInput::ECursorType CursorType) override;

	// Applied in OnSnapInput / PrepareInputForSend. Returns true when Avoid overrides direction.
	// DirOut is -1/0/+1 (0 = stop at freeze edge).
	bool TryGetForcedDirection(int &DirOut) const
	{
		if(!m_AvoidActive || m_AvoidDir == 0)
			return false;
		DirOut = (m_AvoidDir == 2) ? 0 : m_AvoidDir; // 2 = stop marker
		return true;
	}
	// Returns true and sets HookOut when Hook Assist forces release this frame
	bool GetForcedHook(int &HookOut) const
	{
		if(m_ForceHookRelease)
		{
			HookOut = 0;
			return true;
		}
		return false;
	}
	bool IsMenuOpen() const { return m_MenuOpen; }
};

#endif
