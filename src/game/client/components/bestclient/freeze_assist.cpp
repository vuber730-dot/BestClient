/* Copyright © 2026 Teeclient */
#include "freeze_assist.h"

#include <engine/keys.h>
#include <engine/shared/config.h>

#include <game/client/components/controls.h>
#include <game/client/gameclient.h>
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

	float Clampf(float V, float A, float B)
	{
		return std::max(A, std::min(B, V));
	}
}

void CFreezeAssist::OnReset()
{
	m_MenuOpen = false;
	m_AvoidDir = 0;
	m_AvoidUntil = 0.0f;
	m_HookDangerSince = -1.0f;
	m_HookReleased = false;
}

void CFreezeAssist::OnRelease()
{
	m_MenuOpen = false;
	m_AvoidDir = 0;
	m_HookDangerSince = -1.0f;
}

bool CFreezeAssist::CanOpenMenu() const
{
	// Game, lobby/offline, connecting, demo — everywhere except quitting
	const int State = Client()->State();
	if(State == IClient::STATE_QUITTING || State == IClient::STATE_RESTARTING)
		return false;
	if(GameClient()->m_Chat.IsActive() || GameClient()->m_GameConsole.IsActive())
		return false;
	// Allow even if main menus active? Prefer not when full menu open
	if(GameClient()->m_Menus.IsActive() && State != IClient::STATE_ONLINE)
		return true; // lobby/settings: still allow our overlay if not conflicting heavily
	if(GameClient()->m_Menus.IsActive() && State == IClient::STATE_ONLINE)
		return false;
	return true;
}

bool CFreezeAssist::OnInput(const IInput::CEvent &Event)
{
	if((Event.m_Flags & IInput::FLAG_PRESS) && !(Event.m_Flags & IInput::FLAG_REPEAT) && Event.m_Key == KEY_DELETE)
	{
		if(CanOpenMenu() || m_MenuOpen)
		{
			m_MenuOpen = !m_MenuOpen;
			return true;
		}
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

CFreezeAssist::SIceHit CFreezeAssist::ScanIce(vec2 Pos, float Radius) const
{
	SIceHit Result;
	if(!Collision())
		return Result;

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
			const float Dist = distance(Pos, Closest);
			if(Dist <= Radius && Dist < Result.m_Dist)
			{
				Result.m_Hit = true;
				Result.m_Dist = Dist;
				Result.m_Pos = Closest;
			}
		}
	}
	return Result;
}

void CFreezeAssist::ApplyAvoid(vec2 Pos, vec2 Vel, SIceHit Ice)
{
	const float Now = Client()->LocalTime();
	auto &Input = GameClient()->m_Controls.m_aInputData[g_Config.m_ClDummy];

	// Continue holding previous correction briefly (smooth, no flicker)
	if(m_AvoidDir != 0 && Now < m_AvoidUntil)
	{
		Input.m_Direction = m_AvoidDir;
		return;
	}

	if(!g_Config.m_TcAvoidFreeze || !Ice.m_Hit)
	{
		m_AvoidDir = 0;
		return;
	}

	const float Radius = (float)g_Config.m_TcAvoidRadius;
	const float Strength = Clampf(g_Config.m_TcAvoidStrength / 100.0f, 0.1f, 1.0f);
	// Start steering when within strength% of radius (higher strength = earlier)
	const float TriggerDist = Radius * (1.0f - Strength * 0.85f);
	if(Ice.m_Dist > std::max(12.0f, TriggerDist + Radius * 0.15f))
	{
		m_AvoidDir = 0;
		return;
	}

	const float Dx = Ice.m_Pos.x - Pos.x;
	// Moving toward ice horizontally?
	const float Toward = Vel.x * Dx;
	const int WantDir = (Dx > 4.0f) ? -1 : (Dx < -4.0f) ? 1 : 0;

	// Also react if already pressing into the ice
	const bool PressingInto = (Input.m_Direction > 0 && Dx > 0.0f) || (Input.m_Direction < 0 && Dx < 0.0f);
	const bool MovingInto = Toward > 20.0f; // px/tick-ish threshold

	if(WantDir != 0 && (MovingInto || PressingInto || Ice.m_Dist < Radius * 0.45f))
	{
		m_AvoidDir = WantDir;
		m_AvoidUntil = Now + g_Config.m_TcAvoidHoldMs / 1000.0f;
		Input.m_Direction = m_AvoidDir;
	}
	else if(m_AvoidDir != 0 && Now >= m_AvoidUntil)
	{
		m_AvoidDir = 0;
	}
}

void CFreezeAssist::ApplyHook(bool HookHeld, SIceHit Ice)
{
	const float Now = Client()->LocalTime();
	auto &Input = GameClient()->m_Controls.m_aInputData[g_Config.m_ClDummy];

	if(!g_Config.m_TcHookAssist)
	{
		m_HookDangerSince = -1.0f;
		m_HookReleased = false;
		return;
	}

	const bool Danger = HookHeld && Ice.m_Hit;
	if(Danger)
	{
		if(m_HookDangerSince < 0.0f)
			m_HookDangerSince = Now;

		const float HeldMs = (Now - m_HookDangerSince) * 1000.0f;
		// Closer ice → release sooner
		const float Radius = (float)std::max(1, g_Config.m_TcHookRadius);
		const float CloseFactor = Clampf(1.0f - Ice.m_Dist / Radius, 0.0f, 1.0f);
		const float EffectiveHold = g_Config.m_TcHookHoldMs * (1.0f - CloseFactor * 0.6f);

		if(HeldMs >= EffectiveHold)
		{
			Input.m_Hook = 0;
			m_HookReleased = true;
			m_HookDangerSince = -1.0f;
		}
	}
	else
	{
		m_HookDangerSince = -1.0f;
		if(!HookHeld)
			m_HookReleased = false;
	}
}

void CFreezeAssist::OnUpdate()
{
	if(m_MenuOpen)
		return;
	if(Client()->State() != IClient::STATE_ONLINE)
		return;

	const int LocalId = GameClient()->m_Snap.m_LocalClientId;
	if(LocalId < 0 || LocalId >= MAX_CLIENTS)
		return;

	const vec2 Pos = GameClient()->m_aClients[LocalId].m_RegularPredicted.m_Pos;
	const vec2 Vel = GameClient()->m_aClients[LocalId].m_RegularPredicted.m_Vel;
	const bool HookHeld = GameClient()->m_Controls.m_aInputData[g_Config.m_ClDummy].m_Hook != 0;

	const SIceHit AvoidIce = ScanIce(Pos, (float)g_Config.m_TcAvoidRadius);
	const SIceHit HookIce = ScanIce(Pos, (float)g_Config.m_TcHookRadius);

	ApplyAvoid(Pos, Vel, AvoidIce);
	ApplyHook(HookHeld, HookIce);
}

void CFreezeAssist::RenderAlert(const CUIRect &Screen, bool AvoidActive, bool HookActive, float Alpha) const
{
	const float W = 340.0f;
	const float H = 34.0f;
	CUIRect Box = {(Screen.w - W) * 0.5f, 18.0f, W, H};
	Box.Draw(ColorRGBA(0.06f, 0.08f, 0.11f, Alpha * 0.92f), IGraphics::CORNER_ALL, 6.0f);

	CUIRect Stripe = Box;
	Stripe.h = 3.0f;
	Stripe.Draw(HookActive ? ColorRGBA(1.0f, 0.45f, 0.25f, Alpha) : ColorRGBA(0.35f, 0.75f, 1.0f, Alpha), IGraphics::CORNER_T, 6.0f);

	Box.Margin(8.0f, &Box);
	const char *pText = HookActive ? "Teeclient · Hook Assist released hook" : "Teeclient · Avoid Freeze steering";
	if(AvoidActive && HookActive)
		pText = "Teeclient · Avoid + Hook Assist active";
	Ui()->DoLabel(&Box, pText, 11.0f, TEXTALIGN_MC);
}

void CFreezeAssist::RenderMenu(const CUIRect &Screen)
{
	const float W = 360.0f;
	const float H = 360.0f;
	CUIRect Panel = {(Screen.w - W) * 0.5f, std::max(24.0f, (Screen.h - H) * 0.5f), W, H};
	Panel.Draw(ColorRGBA(0.05f, 0.06f, 0.09f, 0.97f), IGraphics::CORNER_ALL, 10.0f);
	Panel.Margin(14.0f, &Panel);

	CUIRect Row;
	Panel.HSplitTop(22.0f, &Row, &Panel);
	Ui()->DoLabel(&Row, "Teeclient — Freeze Assist", 16.0f, TEXTALIGN_ML);
	Panel.HSplitTop(4.0f, nullptr, &Panel);
	Panel.HSplitTop(14.0f, &Row, &Panel);
	Ui()->DoLabel(&Row, "Delete — open/close   Esc — close", 9.0f, TEXTALIGN_ML);
	Panel.HSplitTop(12.0f, nullptr, &Panel);

	// ── Section: Avoid Freeze ──
	Panel.HSplitTop(18.0f, &Row, &Panel);
	Row.Draw(ColorRGBA(0.12f, 0.16f, 0.22f, 0.9f), IGraphics::CORNER_ALL, 4.0f);
	Row.VMargin(8.0f, &Row);
	Ui()->DoLabel(&Row, "Avoid Freeze", 12.0f, TEXTALIGN_ML);
	Panel.HSplitTop(8.0f, nullptr, &Panel);

	Panel.HSplitTop(22.0f, &Row, &Panel);
	if(GameClient()->m_Menus.DoButton_CheckBox(&m_BtnAvoid, "Enable Avoid Freeze", g_Config.m_TcAvoidFreeze, &Row))
		g_Config.m_TcAvoidFreeze = !g_Config.m_TcAvoidFreeze;
	Panel.HSplitTop(4.0f, nullptr, &Panel);

	Panel.HSplitTop(22.0f, &Row, &Panel);
	Ui()->DoScrollbarOption(&m_SlAvoidRadius, &g_Config.m_TcAvoidRadius, &Row, "Scan radius", 24, 200, &CUi::ms_LinearScrollbarScale, 0u, "px");
	Panel.HSplitTop(4.0f, nullptr, &Panel);

	Panel.HSplitTop(22.0f, &Row, &Panel);
	Ui()->DoScrollbarOption(&m_SlAvoidStrength, &g_Config.m_TcAvoidStrength, &Row, "React early", 10, 100, &CUi::ms_LinearScrollbarScale, 0u, "%");
	Panel.HSplitTop(4.0f, nullptr, &Panel);

	Panel.HSplitTop(22.0f, &Row, &Panel);
	Ui()->DoScrollbarOption(&m_SlAvoidHold, &g_Config.m_TcAvoidHoldMs, &Row, "Hold direction", 40, 500, &CUi::ms_LinearScrollbarScale, 0u, "ms");
	Panel.HSplitTop(12.0f, nullptr, &Panel);

	// ── Section: Hook Assist ──
	Panel.HSplitTop(18.0f, &Row, &Panel);
	Row.Draw(ColorRGBA(0.12f, 0.16f, 0.22f, 0.9f), IGraphics::CORNER_ALL, 4.0f);
	Row.VMargin(8.0f, &Row);
	Ui()->DoLabel(&Row, "Hook Assist", 12.0f, TEXTALIGN_ML);
	Panel.HSplitTop(8.0f, nullptr, &Panel);

	Panel.HSplitTop(22.0f, &Row, &Panel);
	if(GameClient()->m_Menus.DoButton_CheckBox(&m_BtnHook, "Enable Hook Assist", g_Config.m_TcHookAssist, &Row))
		g_Config.m_TcHookAssist = !g_Config.m_TcHookAssist;
	Panel.HSplitTop(4.0f, nullptr, &Panel);

	Panel.HSplitTop(22.0f, &Row, &Panel);
	Ui()->DoScrollbarOption(&m_SlHookRadius, &g_Config.m_TcHookRadius, &Row, "Scan radius", 24, 220, &CUi::ms_LinearScrollbarScale, 0u, "px");
	Panel.HSplitTop(4.0f, nullptr, &Panel);

	Panel.HSplitTop(22.0f, &Row, &Panel);
	Ui()->DoScrollbarOption(&m_SlHookHold, &g_Config.m_TcHookHoldMs, &Row, "Hold before release", 50, 1500, &CUi::ms_LinearScrollbarScale, 0u, "ms");
	Panel.HSplitTop(12.0f, nullptr, &Panel);

	// ── Common ──
	Panel.HSplitTop(22.0f, &Row, &Panel);
	if(GameClient()->m_Menus.DoButton_CheckBox(&m_BtnAlert, "Show alert banner", g_Config.m_TcFreezeShowAlert, &Row))
		g_Config.m_TcFreezeShowAlert = !g_Config.m_TcFreezeShowAlert;
	Panel.HSplitTop(4.0f, nullptr, &Panel);

	Panel.HSplitTop(22.0f, &Row, &Panel);
	Ui()->DoScrollbarOption(&m_SlOpacity, &g_Config.m_TcFreezeOpacity, &Row, "Alert opacity", 20, 100, &CUi::ms_LinearScrollbarScale, 0u, "%");
	Panel.HSplitTop(10.0f, nullptr, &Panel);

	Panel.HSplitTop(22.0f, &Row, &Panel);
	if(GameClient()->m_Menus.DoButton_Menu(&m_BtnClose, "Close", 0, &Row))
		m_MenuOpen = false;
}

void CFreezeAssist::OnRender()
{
	const int State = Client()->State();
	if(State == IClient::STATE_QUITTING || State == IClient::STATE_RESTARTING)
		return;

	// Menu available in lobby and in-game
	if(m_MenuOpen)
	{
		Ui()->StartCheck();
		Ui()->Update();
		const CUIRect Screen = *Ui()->Screen();
		Ui()->MapScreen();
		RenderMenu(Screen);
		Ui()->RenderPopupMenus();
		RenderTools()->RenderCursor(Ui()->MousePos(), 24.0f);
		Ui()->FinishCheck();
		Ui()->ClearHotkeys();
		return;
	}

	// Alerts only online
	if(State != IClient::STATE_ONLINE && State != IClient::STATE_DEMOPLAYBACK)
		return;
	if(!g_Config.m_TcFreezeShowAlert)
		return;

	const int LocalId = GameClient()->m_Snap.m_LocalClientId;
	if(LocalId < 0 || LocalId >= MAX_CLIENTS)
		return;

	const vec2 Pos = GameClient()->m_aClients[LocalId].m_RegularPredicted.m_Pos;
	const bool AvoidActive = g_Config.m_TcAvoidFreeze && ScanIce(Pos, (float)g_Config.m_TcAvoidRadius).m_Hit && m_AvoidDir != 0;
	const bool HookHeld = GameClient()->m_Controls.m_aInputData[g_Config.m_ClDummy].m_Hook != 0;
	const bool HookActive = g_Config.m_TcHookAssist && HookHeld && ScanIce(Pos, (float)g_Config.m_TcHookRadius).m_Hit;

	if(!AvoidActive && !HookActive && !m_HookReleased)
		return;

	const float Alpha = Clampf(g_Config.m_TcFreezeOpacity / 100.0f, 0.2f, 1.0f);
	const CUIRect Screen = *Ui()->Screen();
	Ui()->MapScreen();
	RenderAlert(Screen, AvoidActive, HookActive || m_HookReleased, Alpha);
}
