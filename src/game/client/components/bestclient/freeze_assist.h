/* Copyright © 2026 Teeclient */
#ifndef GAME_CLIENT_COMPONENTS_BESTCLIENT_FREEZE_ASSIST_H
#define GAME_CLIENT_COMPONENTS_BESTCLIENT_FREEZE_ASSIST_H

#include <game/client/component.h>
#include <game/client/ui.h>

class CFreezeAssist : public CComponent
{
	bool m_MenuOpen = false;
	float m_HookNearSince = -1.0f;
	bool m_DidAutoJump = false;
	bool m_DidAutoHookRelease = false;

	CButtonContainer m_BtnAvoid;
	CButtonContainer m_BtnHook;
	CButtonContainer m_BtnAlert;
	CButtonContainer m_BtnClose;
	CButtonContainer m_SlRadius;
	CButtonContainer m_SlHookRadius;
	CButtonContainer m_SlHoldMs;
	CButtonContainer m_SlOpacity;

	bool IsFreezeNear(vec2 Pos, float Radius) const;
	void ApplyAssists();
	void RenderPanel(const CUIRect &Screen, bool FreezeNear, bool HookRisk);
	void RenderAlert(const CUIRect &Screen, bool HookRisk, float Alpha) const;

public:
	int Sizeof() const override { return sizeof(*this); }
	void OnReset() override;
	void OnRelease() override;
	void OnUpdate() override;
	void OnRender() override;
	bool OnInput(const IInput::CEvent &Event) override;
};

#endif
