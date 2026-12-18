/* Copyright © 2026 Teeclient */
#include "freeze_assist.h"

#include <engine/keys.h>
#include <engine/shared/config.h>

#include <game/client/gameclient.h>
#include <game/client/components/controls.h>
#include <game/collision.h>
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
	m_HookNearSince = -1.0f;
	m_DidAutoJump = false;
	m_DidAutoHookRelease = false;
}

void CFreezeAssist::OnRelease()
{
	m_MenuOpen = false;
	m_HookNearSince = -1.0f;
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

void CFreezeAssist::ApplyAssists()
{
	if(Client()->State() != IClient::STATE_ONLINE)
		return;
	if(m_MenuOpen)
		return;

	const int LocalId = GameClient()->m_Snap.m_LocalClientId;
	if(LocalId < 0 || LocalId >= MAX_CLIENTS)
		return;

	const int Dummy = g_Config.m_ClDummy;
	auto &Input = GameClient()->m_Controls.m_aInputData[Dummy];

	const vec2 Pos = GameClient()->m_aClients[LocalId].m_RegularPredicted.m_Pos;
	const bool FreezeNearJump = IsFreezeNear(Pos, (float)g_Config.m_TcFreezeRadius);
	const bool FreezeNearHook = IsFreezeNear(Pos, (float)g_Config.m_TcFreezeHookRadius);
	const bool HookHeld = Input.m_Hook != 0;
	const float Now = Client()->LocalTime();

	// Avoid Freeze: hold jump while close to freeze
	if(g_Config.m_TcFreezeAssist && FreezeNearJump)
	{
		Input.m_Jump = 1;
		m_DidAutoJump = true;
	}
	else
	{
		m_DidAutoJump = false;
	}

	// Hook Assist: if hook held near freeze longer than threshold → release
	if(g_Config.m_TcFreezeHookAssist && HookHeld && FreezeNearHook)
	{
		if(m_HookNearSince < 0.0f)
			m_HookNearSince = Now;

		const float HeldMs = (Now - m_HookNearSince) * 1000.0f;
		if(HeldMs >= (float)g_Config.m_TcFreezeHookHoldMs)
		{
			Input.m_Hook = 0;
			m_DidAutoHookRelease = true;
			m_HookNearSince = -1.0f;
		}
	}
	else
	{
		m_HookNearSince = -1.0f;
		if(!HookHeld)
			m_DidAutoHookRelease = false;
	}
}

void CFreezeAssist::OnUpdate()
{
	ApplyAssists();
}

void CFreezeAssist::RenderAlert(const CUIRect &Screen, bool HookRisk, float Alpha) const
{
	const float W = 320.0f;
	const float H = 36.0f;
	CUIRect Box = {(Screen.w - W) * 0.5f, 20.0f, W, H};
	Box.Draw(ColorRGBA(0.07f, 0.09f, 0.12f, Alpha * 0.92f), IGraphics::CORNER_ALL, 6.0f);

	CUIRect Bar = Box;
	Bar.h = 3.0f;
	Bar.Draw(HookRisk ? ColorRGBA(1.0f, 0.40f, 0.25f, Alpha) : ColorRGBA(0.30f, 0.75f, 1.0f, Alpha), IGraphics::CORNER_T, 6.0f);

	Box.Margin(8.0f, &Box);
	const char *pText = HookRisk ? "Teeclient · auto-release hook near freeze" : "Teeclient · auto-jump near freeze";
	Ui()->DoLabel(&Box, pText, 11.0f, TEXTALIGN_MC);
}

void CFreezeAssist::RenderPanel(const CUIRect &Screen, bool FreezeNear, bool HookRisk)
{
	const float W = 340.0f;
	const float H = 300.0f;
	CUIRect Panel = {(Screen.w - W) * 0.5f, std::max(36.0f, Screen.h * 0.12f), W, H};
	Panel.Draw(ColorRGBA(0.05f, 0.06f, 0.09f, 0.96f), IGraphics::CORNER_ALL, 8.0f);
	Panel.Margin(14.0f, &Panel);

	CUIRect Row;
	Panel.HSplitTop(22.0f, &Row, &Panel);
	Ui()->DoLabel(&Row, "Teeclient — Freeze Assist", 15.0f, TEXTALIGN_ML);
	Panel.HSplitTop(4.0f, nullptr, &Panel);
	Panel.HSplitTop(14.0f, &Row, &Panel);
	Ui()->DoLabel(&Row, "Delete — menu  ·  auto jump / auto unhook", 9.0f, TEXTALIGN_ML);
	Panel.HSplitTop(10.0f, nullptr, &Panel);

	Panel.HSplitTop(22.0f, &Row, &Panel);
	if(GameClient()->m_Menus.DoButton_CheckBox(&m_BtnAvoid, "Auto-jump near freeze", g_Config.m_TcFreezeAssist, &Row))
		g_Config.m_TcFreezeAssist = !g_Config.m_TcFreezeAssist;
	Panel.HSplitTop(3.0f, nullptr, &Panel);

	Panel.HSplitTop(22.0f, &Row, &Panel);
	Ui()->DoScrollbarOption(&m_SlRadius, &g_Config.m_TcFreezeRadius, &Row, "Jump radius", 20, 200, &CUi::ms_LinearScrollbarScale, 0u, "px");
	Panel.HSplitTop(8.0f, nullptr, &Panel);

	Panel.HSplitTop(22.0f, &Row, &Panel);
	if(GameClient()->m_Menus.DoButton_CheckBox(&m_BtnHook, "Auto-release hook near freeze", g_Config.m_TcFreezeHookAssist, &Row))
		g_Config.m_TcFreezeHookAssist = !g_Config.m_TcFreezeHookAssist;
	Panel.HSplitTop(3.0f, nullptr, &Panel);

	Panel.HSplitTop(22.0f, &Row, &Panel);
	Ui()->DoScrollbarOption(&m_SlHookRadius, &g_Config.m_TcFreezeHookRadius, &Row, "Hook scan radius", 20, 200, &CUi::ms_LinearScrollbarScale, 0u, "px");
	Panel.HSplitTop(3.0f, nullptr, &Panel);

	Panel.HSplitTop(22.0f, &Row, &Panel);
	Ui()->DoScrollbarOption(&m_SlHoldMs, &g_Config.m_TcFreezeHookHoldMs, &Row, "Hook hold before release", 50, 2000, &CUi::ms_LinearScrollbarScale, 0u, "ms");
	Panel.HSplitTop(8.0f, nullptr, &Panel);

	Panel.HSplitTop(22.0f, &Row, &Panel);
	if(GameClient()->m_Menus.DoButton_CheckBox(&m_BtnAlert, "Show alert banner", g_Config.m_TcFreezeShowAlert, &Row))
		g_Config.m_TcFreezeShowAlert = !g_Config.m_TcFreezeShowAlert;
	Panel.HSplitTop(3.0f, nullptr, &Panel);

	Panel.HSplitTop(22.0f, &Row, &Panel);
	Ui()->DoScrollbarOption(&m_SlOpacity, &g_Config.m_TcFreezeOpacity, &Row, "Alert opacity", 20, 100, &CUi::ms_LinearScrollbarScale, 0u, "%");
	Panel.HSplitTop(8.0f, nullptr, &Panel);

	Panel.HSplitTop(16.0f, &Row, &Panel);
	char aStatus[128];
	if(HookRisk)
		str_copy(aStatus, "Active: hook risk");
	else if(FreezeNear)
		str_copy(aStatus, "Active: freeze in jump range");
	else
		str_copy(aStatus, "Idle");
	Ui()->DoLabel(&Row, aStatus, 10.0f, TEXTALIGN_ML);

	Panel.HSplitTop(8.0f, nullptr, &Panel);
	Panel.HSplitTop(22.0f, &Row, &Panel);
	if(GameClient()->m_Menus.DoButton_Menu(&m_BtnClose, "Close (Delete)", 0, &Row))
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
	const bool HookHeld = GameClient()->m_Controls.m_aInputData[g_Config.m_ClDummy].m_Hook != 0;
	const bool FreezeNear = IsFreezeNear(Pos, (float)g_Config.m_TcFreezeRadius);
	const bool HookFreeze = IsFreezeNear(Pos, (float)g_Config.m_TcFreezeHookRadius);
	const bool HookRisk = HookHeld && HookFreeze;

	const float Alpha = std::max(0.2f, std::min(1.0f, g_Config.m_TcFreezeOpacity / 100.0f));

	// Settings menu WITH cursor
	if(m_MenuOpen)
	{
		Ui()->StartCheck();
		Ui()->Update();
		const CUIRect Screen = *Ui()->Screen();
		Ui()->MapScreen();
		RenderPanel(Screen, FreezeNear, HookRisk);
		Ui()->RenderPopupMenus();
		RenderTools()->RenderCursor(Ui()->MousePos(), 24.0f);
		Ui()->FinishCheck();
		Ui()->ClearHotkeys();
		return;
	}

	// Alert only — no cursor
	if(g_Config.m_TcFreezeShowAlert &&
		((g_Config.m_TcFreezeAssist && FreezeNear) || (g_Config.m_TcFreezeHookAssist && HookRisk)))
	{
		const CUIRect Screen = *Ui()->Screen();
		Ui()->MapScreen();
		RenderAlert(Screen, HookRisk, Alpha);
	}
}
