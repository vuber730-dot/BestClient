/* Copyright © 2026 BestProject Team */
#include "freeze_assist.h"

#include <engine/keys.h>
#include <engine/shared/config.h>

#include <game/client/gameclient.h>
#include <game/collision.h>
#include <game/localization.h>
#include <game/mapitems.h>

#include <algorithm>
#include <cmath>

namespace
{
	bool IsFreezeTile(int Tile)
	{
		return Tile == TILE_FREEZE || Tile == TILE_DFREEZE || Tile == TILE_LFREEZE;
	}
}

void CFreezeAssist::OnReset()
{
	m_MenuOpen = false;
}

void CFreezeAssist::OnRelease()
{
	m_MenuOpen = false;
}

bool CFreezeAssist::OnInput(const IInput::CEvent &Event)
{
	if((Event.m_Flags & IInput::FLAG_PRESS) && !(Event.m_Flags & IInput::FLAG_REPEAT) && Event.m_Key == KEY_DELETE &&
		!GameClient()->m_Chat.IsActive() && !GameClient()->m_GameConsole.IsActive() && !GameClient()->m_Menus.IsActive())
	{
		m_MenuOpen = !m_MenuOpen;
		return true;
	}

	if(!m_MenuOpen)
		return false;

	Ui()->OnInput(Event);
	if((Event.m_Flags & IInput::FLAG_PRESS) && Event.m_Key == KEY_ESCAPE)
	{
		m_MenuOpen = false;
		return true;
	}
	return true;
}

bool CFreezeAssist::IsFreezeNear(vec2 Pos, float Radius) const
{
	if(!Collision())
		return false;

	const int CenterX = (int)std::floor(Pos.x / 32.0f);
	const int CenterY = (int)std::floor(Pos.y / 32.0f);
	const int TileRadius = (int)std::ceil(Radius / 32.0f) + 1;
	for(int y = -TileRadius; y <= TileRadius; y++)
	{
		for(int x = -TileRadius; x <= TileRadius; x++)
		{
			const vec2 TileCenter((CenterX + x) * 32.0f + 16.0f, (CenterY + y) * 32.0f + 16.0f);
			const int Index = Collision()->GetMapIndex(TileCenter);
			if(Index < 0 || !Collision()->TileExists(Index))
				continue;
			if(!IsFreezeTile(Collision()->GetTileIndex(Index)) && !IsFreezeTile(Collision()->GetFrontTileIndex(Index)))
				continue;

			const vec2 Closest(
				std::clamp(Pos.x, TileCenter.x - 16.0f, TileCenter.x + 16.0f),
				std::clamp(Pos.y, TileCenter.y - 16.0f, TileCenter.y + 16.0f));
			if(distance(Pos, Closest) <= Radius)
				return true;
		}
	}
	return false;
}

void CFreezeAssist::RenderPanel(const CUIRect &Screen, bool FreezeNearAvoid, bool FreezeNearHook, bool HookHeld)
{
	const float Width = 340.0f;
	const float Height = 230.0f;
	CUIRect Panel = {(Screen.w - Width) * 0.5f, std::max(24.0f, Screen.h * 0.14f), Width, Height};
	Panel.Draw(ColorRGBA(0.035f, 0.045f, 0.06f, 0.94f), IGraphics::CORNER_ALL, 8.0f);
	Panel.Margin(12.0f, &Panel);

	CUIRect Row;
	Panel.HSplitTop(22.0f, &Row, &Panel);
	Ui()->DoLabel(&Row, "Freeze Assist", 16.0f, TEXTALIGN_ML);
	Panel.HSplitTop(8.0f, nullptr, &Panel);

	// Avoid Freeze enable
	Panel.HSplitTop(22.0f, &Row, &Panel);
	if(GameClient()->m_Menus.DoButton_CheckBox(&m_AvoidFreezeButton, "Avoid Freeze warnings", g_Config.m_FreezeAssistAvoidWarnings, &Row))
		g_Config.m_FreezeAssistAvoidWarnings = !g_Config.m_FreezeAssistAvoidWarnings;
	Panel.HSplitTop(4.0f, nullptr, &Panel);

	// Avoid radius slider
	Panel.HSplitTop(22.0f, &Row, &Panel);
	Ui()->DoScrollbarOption(&m_AvoidRadiusSlider, &g_Config.m_FreezeAssistAvoidRadius, &Row, "Avoid radius", 20, 200, &CUi::ms_LinearScrollbarScale, 0u, "px");
	Panel.HSplitTop(8.0f, nullptr, &Panel);

	// Hook Assist enable
	Panel.HSplitTop(22.0f, &Row, &Panel);
	if(GameClient()->m_Menus.DoButton_CheckBox(&m_HookAssistButton, "Hook Assist warnings", g_Config.m_FreezeAssistHookWarnings, &Row))
		g_Config.m_FreezeAssistHookWarnings = !g_Config.m_FreezeAssistHookWarnings;
	Panel.HSplitTop(4.0f, nullptr, &Panel);

	// Hook radius slider
	Panel.HSplitTop(22.0f, &Row, &Panel);
	Ui()->DoScrollbarOption(&m_HookRadiusSlider, &g_Config.m_FreezeAssistHookRadius, &Row, "Hook radius", 20, 200, &CUi::ms_LinearScrollbarScale, 0u, "px");
	Panel.HSplitTop(8.0f, nullptr, &Panel);

	// Status
	Panel.HSplitTop(18.0f, &Row, &Panel);
	const char *pStatus = "Status: OK";
	if(FreezeNearAvoid && FreezeNearHook && HookHeld)
		pStatus = "Status: Freeze near + Hook held";
	else if(FreezeNearAvoid)
		pStatus = "Status: Freeze nearby (Avoid)";
	else if(FreezeNearHook && HookHeld)
		pStatus = "Status: Freeze near while Hook held";
	Ui()->DoLabel(&Row, pStatus, 10.0f, TEXTALIGN_ML);

	Panel.HSplitTop(6.0f, nullptr, &Panel);
	Panel.HSplitTop(22.0f, &Row, &Panel);
	if(GameClient()->m_Menus.DoButton_Menu(&m_CloseButton, "Close (Delete)", 0, &Row))
		m_MenuOpen = false;
}

void CFreezeAssist::OnRender()
{
	if(Client()->State() != IClient::STATE_ONLINE && Client()->State() != IClient::STATE_DEMOPLAYBACK)
		return;

	const int LocalId = GameClient()->m_Snap.m_LocalClientId;
	if(LocalId < 0 || LocalId >= MAX_CLIENTS)
		return;

	const vec2 Pos = GameClient()->m_aClients[LocalId].m_RegularPredicted.m_Pos;
	const float AvoidRadius = (float)g_Config.m_FreezeAssistAvoidRadius;
	const float HookRadius = (float)g_Config.m_FreezeAssistHookRadius;
	const bool FreezeNearAvoid = IsFreezeNear(Pos, AvoidRadius);
	const bool FreezeNearHook = IsFreezeNear(Pos, HookRadius);
	const bool HookHeld = GameClient()->m_Controls.m_aInputData[g_Config.m_ClDummy].m_Hook != 0;

	const bool ShowWarning = !m_MenuOpen &&
		((g_Config.m_FreezeAssistAvoidWarnings && FreezeNearAvoid) ||
			(g_Config.m_FreezeAssistHookWarnings && FreezeNearHook && HookHeld));

	if(!m_MenuOpen && !ShowWarning)
		return;

	// Warning only — no menu cursor, no mouse capture
	if(ShowWarning)
	{
		const CUIRect Screen = *Ui()->Screen();
		Ui()->MapScreen();

		CUIRect Alert = {(Screen.w - 340.0f) * 0.5f, 28.0f, 340.0f, 36.0f};
		Alert.Draw(ColorRGBA(0.55f, 0.12f, 0.08f, 0.90f), IGraphics::CORNER_ALL, 6.0f);
		Alert.Margin(8.0f, &Alert);
		const char *pWarning = (g_Config.m_FreezeAssistHookWarnings && FreezeNearHook && HookHeld) ?
			"Freeze nearby — Hook is held; consider releasing" :
			"Freeze nearby — be careful";
		Ui()->DoLabel(&Alert, pWarning, 11.0f, TEXTALIGN_MC);
		return;
	}

	// Settings panel (Delete) — UI + cursor only here
	Ui()->StartCheck();
	Ui()->Update();
	const CUIRect Screen = *Ui()->Screen();
	Ui()->MapScreen();
	RenderPanel(Screen, FreezeNearAvoid, FreezeNearHook, HookHeld);
	Ui()->RenderPopupMenus();
	RenderTools()->RenderCursor(Ui()->MousePos(), 24.0f);
	Ui()->FinishCheck();
	Ui()->ClearHotkeys();
}
