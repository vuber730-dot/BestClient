/* Copyright © 2026 BestProject Team */
#ifndef GAME_CLIENT_COMPONENTS_BESTCLIENT_FREEZE_ASSIST_H
#define GAME_CLIENT_COMPONENTS_BESTCLIENT_FREEZE_ASSIST_H

#include <game/client/component.h>
#include <game/client/ui.h>

class CFreezeAssist : public CComponent
{
	bool m_MenuOpen = false;
	CButtonContainer m_AvoidFreezeButton;
	CButtonContainer m_HookAssistButton;
	CButtonContainer m_CloseButton;
	CButtonContainer m_AvoidRadiusSlider;
	CButtonContainer m_HookRadiusSlider;

	bool IsFreezeNear(vec2 Pos, float Radius) const;
	void RenderPanel(const CUIRect &Screen, bool FreezeNearAvoid, bool FreezeNearHook, bool HookHeld);

public:
	int Sizeof() const override { return sizeof(*this); }
	void OnReset() override;
	void OnRelease() override;
	void OnRender() override;
	bool OnInput(const IInput::CEvent &Event) override;
};

#endif
