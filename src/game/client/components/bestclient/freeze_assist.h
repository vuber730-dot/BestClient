/* Copyright © 2026 Teeclient */
#ifndef GAME_CLIENT_COMPONENTS_BESTCLIENT_FREEZE_ASSIST_H
#define GAME_CLIENT_COMPONENTS_BESTCLIENT_FREEZE_ASSIST_H

#include <base/vmath.h>
#include <game/client/component.h>
#include <game/client/ui.h>

class CFreezeAssist : public CComponent
{
	bool m_MenuOpen = false;

	// Avoid state (smooth steering)
	int m_AvoidDir = 0; // -1 left, +1 right, 0 none
	float m_AvoidUntil = 0.0f;

	// Hook state
	float m_HookDangerSince = -1.0f;
	bool m_HookReleased = false;

	// UI
	CButtonContainer m_BtnAvoid;
	CButtonContainer m_BtnHook;
	CButtonContainer m_BtnAlert;
	CButtonContainer m_BtnClose;
	CButtonContainer m_SlAvoidRadius;
	CButtonContainer m_SlAvoidStrength;
	CButtonContainer m_SlAvoidHold;
	CButtonContainer m_SlHookRadius;
	CButtonContainer m_SlHookHold;
	CButtonContainer m_SlOpacity;

	struct SIceHit
	{
		bool m_Hit = false;
		vec2 m_Pos = vec2(0.f, 0.f);
		float m_Dist = 1e9f;
	};

	SIceHit ScanIce(vec2 Pos, float Radius) const;
	void ApplyAvoid(vec2 Pos, vec2 Vel, SIceHit Ice);
	void ApplyHook(bool HookHeld, SIceHit Ice);
	void RenderMenu(const CUIRect &Screen);
	void RenderAlert(const CUIRect &Screen, bool AvoidActive, bool HookActive, float Alpha) const;
	bool CanOpenMenu() const;

public:
	int Sizeof() const override { return sizeof(*this); }
	void OnReset() override;
	void OnRelease() override;
	void OnUpdate() override;
	void OnRender() override;
	bool OnInput(const IInput::CEvent &Event) override;
};

#endif
