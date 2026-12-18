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

bool CFreezeAssist::IsFreezeTile(int Tile) const
{
	return Tile == TILE_FREEZE || Tile == TILE_DFREEZE || Tile == TILE_LFREEZE;
}

void CFreezeAssist::OnReset()
{
	SetMenuOpen(false);
	m_AvoidDir = 0;
	m_AvoidHoldUntil = 0.f;
	m_AvoidCooldownUntil = 0.f;
	m_AvoidActive = false;
	m_LastThreat = SThreat{};
	m_HookThreatSince = -1.f;
	m_HookActive = false;
	m_HookJustReleased = false;
	m_HookReleasedUntil = 0.f;
}

void CFreezeAssist::OnRelease()
{
	SetMenuOpen(false);
	m_AvoidDir = 0;
	m_AvoidActive = false;
	m_LastThreat = SThreat{};
	m_HookThreatSince = -1.f;
	m_HookActive = false;
	m_HookJustReleased = false;
	m_HookReleasedUntil = 0.f;
}

void CFreezeAssist::SetMenuOpen(bool Open)
{
	if(m_MenuOpen == Open)
		return;

	m_MenuOpen = Open;
	if(m_MenuOpen)
	{
		// Unlock mouse for UI: absolute mode + feed UI cursor path
		m_MouseUnlocked = true;
		m_LastUiMousePos = Ui()->MousePos();
		Input()->MouseModeAbsolute();
		// Center UI cursor in panel area
		const CUIRect *pScreen = Ui()->Screen();
		const vec2 WindowSize = vec2(Graphics()->WindowWidth(), Graphics()->WindowHeight());
		const vec2 TargetUi = vec2(pScreen->w * 0.5f, pScreen->h * 0.5f);
		const vec2 TargetWin = TargetUi / vec2(pScreen->w, pScreen->h) * WindowSize;
		const vec2 Cur = Ui()->UpdatedMousePos();
		Ui()->OnCursorMove(TargetWin.x - Cur.x, TargetWin.y - Cur.y);
	}
	else if(m_MouseUnlocked)
	{
		Ui()->ClosePopupMenus();
		Ui()->ClearHotkeys();
		m_MouseUnlocked = false;
		// Restore relative mouse for aiming (unless another UI needs absolute)
		if(!GameClient()->m_Menus.IsActive() && !GameClient()->m_GameConsole.IsActive())
			Input()->MouseModeRelative();
		if(m_LastUiMousePos.has_value())
		{
			const CUIRect *pScreen = Ui()->Screen();
			const vec2 WindowSize = vec2(Graphics()->WindowWidth(), Graphics()->WindowHeight());
			const vec2 TargetWin = m_LastUiMousePos.value() / vec2(pScreen->w, pScreen->h) * WindowSize;
			const vec2 Cur = Ui()->UpdatedMousePos();
			Ui()->OnCursorMove(TargetWin.x - Cur.x, TargetWin.y - Cur.y);
		}
		m_LastUiMousePos.reset();
	}
}

bool CFreezeAssist::OnCursorMove(float x, float y, IInput::ECursorType CursorType)
{
	// Consume mouse deltas while menu is open so Controls does not aim
	if(!m_MenuOpen || !m_MouseUnlocked)
		return false;

	Ui()->ConvertMouseMove(&x, &y, CursorType);
	Ui()->OnCursorMove(x, y);
	return true;
}

bool CFreezeAssist::OnInput(const IInput::CEvent &Event)
{
	if((Event.m_Flags & IInput::FLAG_PRESS) && !(Event.m_Flags & IInput::FLAG_REPEAT) && Event.m_Key == KEY_DELETE)
	{
		const int State = Client()->State();
		if(State == IClient::STATE_QUITTING || State == IClient::STATE_RESTARTING)
			return false;
		if(GameClient()->m_Chat.IsActive() || GameClient()->m_GameConsole.IsActive())
			return false;
		if(State == IClient::STATE_ONLINE && GameClient()->m_Menus.IsActive())
			return false;

		SetMenuOpen(!m_MenuOpen);
		return true;
	}

	if(!m_MenuOpen)
		return false;

	// All keys/mouse buttons go to UI while menu is open (blocks game binds)
	Ui()->OnInput(Event);
	if((Event.m_Flags & IInput::FLAG_PRESS) && Event.m_Key == KEY_ESCAPE)
	{
		SetMenuOpen(false);
		return true;
	}
	return true;
}

CFreezeAssist::SThreat CFreezeAssist::EvaluateThreat(vec2 Pos, vec2 Vel, float Radius, float LookaheadTicks) const
{
	SThreat Out;
	if(!Collision() || Radius <= 1.f)
		return Out;

	// Predict a few steps along velocity for more reliable detection
	const float Dt = LookaheadTicks / 50.0f;
	const vec2 PredPos = Pos + Vel * Dt;
	// Also sample mid-point to catch tight corners
	const vec2 MidPos = Pos + Vel * (Dt * 0.5f);

	const int CenterX = (int)std::floor(Pos.x / 32.0f);
	const int CenterY = (int)std::floor(Pos.y / 32.0f);
	const int TileRadius = (int)std::ceil(Radius / 32.0f) + 3;

	float BestScore = 1e12f;
	vec2 BestIce = Pos;
	float BestDist = 1e9f;
	float BestApproach = 0.f;

	auto ScoreTile = [&](const vec2 &TileCenter) {
		const vec2 ClosestNow(
			std::clamp(Pos.x, TileCenter.x - 16.0f, TileCenter.x + 16.0f),
			std::clamp(Pos.y, TileCenter.y - 16.0f, TileCenter.y + 16.0f));
		const vec2 ClosestMid(
			std::clamp(MidPos.x, TileCenter.x - 16.0f, TileCenter.x + 16.0f),
			std::clamp(MidPos.y, TileCenter.y - 16.0f, TileCenter.y + 16.0f));
		const vec2 ClosestPred(
			std::clamp(PredPos.x, TileCenter.x - 16.0f, TileCenter.x + 16.0f),
			std::clamp(PredPos.y, TileCenter.y - 16.0f, TileCenter.y + 16.0f));

		const float DistNow = distance(Pos, ClosestNow);
		const float DistMid = distance(MidPos, ClosestMid);
		const float DistPred = distance(PredPos, ClosestPred);

		if(DistNow > Radius && DistMid > Radius && DistPred > Radius)
			return;

		// How fast we close the gap (positive = approaching)
		const float Approach = DistNow - DistPred;
		// Prefer tiles we are about to hit soon and that are close
		const float Score = DistPred * 1.15f + DistMid * 0.35f - Approach * 10.0f;
		if(Score < BestScore)
		{
			BestScore = Score;
			BestIce = ClosestNow;
			BestDist = DistNow;
			BestApproach = Approach;
		}
	};

	for(int ty = -TileRadius; ty <= TileRadius; ty++)
	{
		for(int tx = -TileRadius; tx <= TileRadius; tx++)
		{
			const vec2 TileCenter((CenterX + tx) * 32.0f + 16.0f, (CenterY + ty) * 32.0f + 16.0f);
			const int Index = Collision()->GetMapIndex(TileCenter);
			if(Index < 0 || !Collision()->TileExists(Index))
				continue;
			if(!IsFreezeTile(Collision()->GetTileIndex(Index)) && !IsFreezeTile(Collision()->GetFrontTileIndex(Index)))
				continue;
			ScoreTile(TileCenter);
		}
	}

	if(BestDist > Radius * 1.08f && BestScore > Radius * 1.2f)
		return Out;

	Out.m_Valid = true;
	Out.m_IcePos = BestIce;
	Out.m_Dist = BestDist;
	Out.m_Approach = BestApproach;

	// Escape direction: push away from the ice on X axis
	const float Dx = BestIce.x - Pos.x;
	if(Dx > 8.0f)
		Out.m_EscapeDir = -1;
	else if(Dx < -8.0f)
		Out.m_EscapeDir = 1;
	else
	{
		// Nearly above/below — prefer opposite of current velocity, or left as default
		if(std::fabs(Vel.x) > 15.0f)
			Out.m_EscapeDir = (Vel.x > 0.0f) ? -1 : 1;
		else
			Out.m_EscapeDir = -1;
	}
	return Out;
}

void CFreezeAssist::ModuleAvoidFreeze(vec2 Pos, vec2 Vel, bool AlreadyFrozen)
{
	const float Now = Client()->LocalTime();
	auto &Input = GameClient()->m_Controls.m_aInputData[g_Config.m_ClDummy];
	m_AvoidActive = false;

	if(!g_Config.m_TcAvoidFreeze || AlreadyFrozen)
	{
		m_AvoidDir = 0;
		return;
	}

	// Hold previous decision for smoothness
	if(m_AvoidDir != 0 && Now < m_AvoidHoldUntil)
	{
		Input.m_Direction = m_AvoidDir;
		m_AvoidActive = true;
		return;
	}

	if(Now < m_AvoidCooldownUntil)
	{
		m_AvoidDir = 0;
		return;
	}

	const SThreat Threat = EvaluateThreat(Pos, Vel, (float)g_Config.m_TcAvoidRadius, (float)g_Config.m_TcAvoidLookahead);
	m_LastThreat = Threat;
	if(!Threat.m_Valid)
	{
		m_AvoidDir = 0;
		return;
	}

	const float SpeedX = std::fabs(Vel.x);
	const float MinSpeed = (float)g_Config.m_TcAvoidMinSpeed / 50.0f;
	const bool ClosingIn = Threat.m_Approach > 28.0f || Threat.m_Dist < g_Config.m_TcAvoidRadius * 0.38f;
	const bool FastEnough = SpeedX >= MinSpeed || Threat.m_Dist < g_Config.m_TcAvoidRadius * 0.42f;
	const bool PressingInto =
		(Input.m_Direction > 0 && Threat.m_EscapeDir < 0) ||
		(Input.m_Direction < 0 && Threat.m_EscapeDir > 0);

	// Don't fight the player if they are not in danger and not walking into the ice
	if(!ClosingIn && !PressingInto)
	{
		m_AvoidDir = 0;
		return;
	}
	if(!FastEnough && !PressingInto && Threat.m_Dist > g_Config.m_TcAvoidRadius * 0.55f)
	{
		m_AvoidDir = 0;
		return;
	}

	m_AvoidDir = Threat.m_EscapeDir;
	m_AvoidHoldUntil = Now + g_Config.m_TcAvoidHoldMs / 1000.0f;
	m_AvoidCooldownUntil = m_AvoidHoldUntil + g_Config.m_TcAvoidCooldownMs / 1000.0f;
	Input.m_Direction = m_AvoidDir;
	m_AvoidActive = true;
}

void CFreezeAssist::ModuleHookAssist(vec2 Pos, vec2 Vel, bool HookHeld, bool AlreadyFrozen)
{
	const float Now = Client()->LocalTime();
	auto &Input = GameClient()->m_Controls.m_aInputData[g_Config.m_ClDummy];
	m_HookActive = false;

	// Clear "just released" after a short display window
	if(m_HookJustReleased && Now >= m_HookReleasedUntil)
		m_HookJustReleased = false;

	if(!g_Config.m_TcHookAssist || AlreadyFrozen)
	{
		m_HookThreatSince = -1.f;
		return;
	}

	if(!HookHeld)
	{
		m_HookThreatSince = -1.f;
		return;
	}

	const SThreat Threat = EvaluateThreat(Pos, Vel, (float)g_Config.m_TcHookRadius, (float)std::max(2, g_Config.m_TcAvoidLookahead));
	if(Threat.m_Valid)
		m_LastThreat = Threat;

	if(!Threat.m_Valid)
	{
		m_HookThreatSince = -1.f;
		return;
	}

	const float PullSens = g_Config.m_TcHookPullFactor / 100.0f;
	const bool PullToward = Threat.m_Approach > (26.0f * (1.15f - PullSens * 0.85f));
	const bool VeryClose = Threat.m_Dist < g_Config.m_TcHookRadius * (0.52f - PullSens * 0.18f);
	if(!PullToward && !VeryClose)
	{
		m_HookThreatSince = -1.f;
		return;
	}

	m_HookActive = true;
	if(m_HookThreatSince < 0.f)
		m_HookThreatSince = Now;

	const float HeldMs = (Now - m_HookThreatSince) * 1000.0f;
	const float Close = std::clamp(1.f - Threat.m_Dist / (float)std::max(1, g_Config.m_TcHookRadius), 0.f, 1.f);
	// Release sooner when very close and pull is strong
	const float Effective = g_Config.m_TcHookHoldMs * (1.f - Close * 0.60f * PullSens);

	if(HeldMs >= Effective)
	{
		Input.m_Hook = 0;
		m_HookJustReleased = true;
		m_HookReleasedUntil = Now + 0.55f; // show alert a bit longer
		m_HookThreatSince = -1.f;
		m_HookActive = true;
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

	const auto &Core = GameClient()->m_aClients[LocalId].m_RegularPredicted;
	const bool Frozen = Core.m_IsInFreeze || Core.m_DeepFrozen || Core.m_LiveFrozen;
	const bool HookHeld = GameClient()->m_Controls.m_aInputData[g_Config.m_ClDummy].m_Hook != 0;

	ModuleAvoidFreeze(Core.m_Pos, Core.m_Vel, Frozen);
	ModuleHookAssist(Core.m_Pos, Core.m_Vel, HookHeld, Frozen);
}

void CFreezeAssist::RenderAlert(const CUIRect &Screen, float Alpha) const
{
	const float W = 380.0f;
	const float H = 36.0f;
	CUIRect Box = {(Screen.w - W) * 0.5f, 14.0f, W, H};
	Box.Draw(ColorRGBA(0.05f, 0.07f, 0.10f, Alpha * 0.94f), IGraphics::CORNER_ALL, 7.0f);
	CUIRect Stripe = Box;
	Stripe.h = 3.0f;
	const bool Danger = m_HookActive || m_HookJustReleased;
	Stripe.Draw(Danger ? ColorRGBA(1.f, 0.42f, 0.22f, Alpha) : ColorRGBA(0.32f, 0.72f, 1.f, Alpha), IGraphics::CORNER_T, 7.0f);
	Box.Margin(8.0f, &Box);
	const char *pText = "Teeclient";
	if(m_AvoidActive && Danger)
		pText = "Teeclient · Avoid Freeze + Hook Assist";
	else if(Danger)
		pText = "Teeclient · Hook Assist";
	else if(m_AvoidActive)
		pText = "Teeclient · Avoid Freeze";
	Ui()->DoLabel(&Box, pText, 11.0f, TEXTALIGN_MC);
}

void CFreezeAssist::RenderThreatMarker() const
{
	if(!g_Config.m_TcFreezeDrawMarker)
		return;
	if(!m_LastThreat.m_Valid)
		return;
	if(!m_AvoidActive && !m_HookActive && !m_HookJustReleased)
		return;

	const int LocalId = GameClient()->m_Snap.m_LocalClientId;
	if(LocalId < 0 || LocalId >= MAX_CLIENTS)
		return;

	const auto &Core = GameClient()->m_aClients[LocalId].m_RegularPredicted;
	const vec2 From = Core.m_Pos;
	const vec2 To = m_LastThreat.m_IcePos;
	const float Dist = distance(From, To);
	if(Dist < 4.0f)
		return;

	// Simple world-space line toward the threat
	const float Alpha = std::max(0.25f, std::min(0.95f, g_Config.m_TcFreezeOpacity / 100.f));
	const bool Danger = m_HookActive || m_HookJustReleased;
	const ColorRGBA Col = Danger ? ColorRGBA(1.f, 0.45f, 0.25f, Alpha * 0.85f) : ColorRGBA(0.35f, 0.75f, 1.f, Alpha * 0.75f);

	IGraphics::CLineItem Line(From.x, From.y, To.x, To.y);
	Graphics()->TextureClear();
	Graphics()->LinesBegin();
	Graphics()->SetColor(Col);
	Graphics()->LinesDraw(&Line, 1);
	Graphics()->LinesEnd();

	// Small cross at ice position
	const float S = 6.0f;
	IGraphics::CLineItem Cross[2] = {
		{To.x - S, To.y, To.x + S, To.y},
		{To.x, To.y - S, To.x, To.y + S}};
	Graphics()->LinesBegin();
	Graphics()->SetColor(Col);
	Graphics()->LinesDraw(Cross, 2);
	Graphics()->LinesEnd();
}

void CFreezeAssist::RenderMenu(const CUIRect &Screen)
{
	// Modern dark + violet panel
	const float W = 720.0f;
	const float H = 460.0f;
	CUIRect Root = {(Screen.w - W) * 0.5f, std::max(10.0f, (Screen.h - H) * 0.5f), W, H};

	// Outer frame
	Root.Draw(ColorRGBA(0.06f, 0.05f, 0.10f, 0.98f), IGraphics::CORNER_ALL, 12.0f);
	// Accent border strip on left
	CUIRect Accent = Root;
	Accent.w = 3.0f;
	Accent.Draw(ColorRGBA(0.55f, 0.30f, 0.95f, 0.95f), IGraphics::CORNER_L, 12.0f);

	CUIRect Body = Root;
	Body.Margin(12.0f, &Body);

	// Sidebar
	CUIRect Sidebar, Main;
	Body.VSplitLeft(150.0f, &Sidebar, &Main);
	Main.VMargin(10.0f, &Main);

	Sidebar.Draw(ColorRGBA(0.08f, 0.07f, 0.12f, 0.95f), IGraphics::CORNER_ALL, 8.0f);
	Sidebar.Margin(10.0f, &Sidebar);

	CUIRect Row;
	Sidebar.HSplitTop(28.0f, &Row, &Sidebar);
	Ui()->DoLabel(&Row, "Teeclient", 16.0f, TEXTALIGN_ML);
	Sidebar.HSplitTop(4.0f, nullptr, &Sidebar);
	Sidebar.HSplitTop(14.0f, &Row, &Sidebar);
	Ui()->DoLabel(&Row, "Freeze Assist", 10.0f, TEXTALIGN_ML);
	Sidebar.HSplitTop(16.0f, nullptr, &Sidebar);

	// Sidebar sections (visual only)
	Sidebar.HSplitTop(26.0f, &Row, &Sidebar);
	Row.Draw(ColorRGBA(0.35f, 0.18f, 0.65f, 0.55f), IGraphics::CORNER_ALL, 6.0f);
	Row.VMargin(8.0f, &Row);
	Ui()->DoLabel(&Row, "Главная", 11.0f, TEXTALIGN_ML);
	Sidebar.HSplitTop(6.0f, nullptr, &Sidebar);
	Sidebar.HSplitTop(22.0f, &Row, &Sidebar);
	Row.VMargin(8.0f, &Row);
	Ui()->DoLabel(&Row, "Авойд Фриз", 11.0f, TEXTALIGN_ML);
	Sidebar.HSplitTop(4.0f, nullptr, &Sidebar);
	Sidebar.HSplitTop(22.0f, &Row, &Sidebar);
	Row.VMargin(8.0f, &Row);
	Ui()->DoLabel(&Row, "Хук Асист", 11.0f, TEXTALIGN_ML);

	Sidebar.HSplitBottom(40.0f, &Sidebar, &Row);
	Row.HSplitTop(14.0f, &Row, nullptr);
	Ui()->DoLabel(&Row, "Delete / Esc", 9.0f, TEXTALIGN_ML);

	// Header
	Main.HSplitTop(22.0f, &Row, &Main);
	Ui()->DoLabel(&Row, "ГЛАВНАЯ", 15.0f, TEXTALIGN_ML);
	Main.HSplitTop(3.0f, nullptr, &Main);
	Main.HSplitTop(14.0f, &Row, &Main);
	Ui()->DoLabel(&Row, "Добро пожаловать в Teeclient", 10.0f, TEXTALIGN_ML);
	Main.HSplitTop(12.0f, nullptr, &Main);

	// Two cards
	CUIRect LeftCard, RightCard;
	Main.HSplitTop(270.0f, &Row, &Main);
	Row.VSplitMid(&LeftCard, &RightCard, 12.0f);

	auto DrawCardHeader = [&](CUIRect &Card, const char *pTitle) {
		Card.Draw(ColorRGBA(0.09f, 0.08f, 0.14f, 0.96f), IGraphics::CORNER_ALL, 10.0f);
		Card.Margin(12.0f, &Card);
		CUIRect Head;
		Card.HSplitTop(22.0f, &Head, &Card);
		Ui()->DoLabel(&Head, pTitle, 13.0f, TEXTALIGN_ML);
		Card.HSplitTop(8.0f, nullptr, &Card);
	};

	// —— Avoid card ——
	{
		CUIRect Card = LeftCard;
		DrawCardHeader(Card, "АВОЙД ФРИЗ");

		CUIRect Line;
		Card.HSplitTop(22.0f, &Line, &Card);
		if(GameClient()->m_Menus.DoButton_CheckBox(&m_BtnAvoid, "Включено", g_Config.m_TcAvoidFreeze, &Line))
			g_Config.m_TcAvoidFreeze = !g_Config.m_TcAvoidFreeze;
		Card.HSplitTop(8.0f, nullptr, &Card);

		Card.HSplitTop(22.0f, &Line, &Card);
		Ui()->DoScrollbarOption(&m_SlAvoidRadius, &g_Config.m_TcAvoidRadius, &Line, "Дистанция", 24, 220, &CUi::ms_LinearScrollbarScale, 0u, "px");
		Card.HSplitTop(6.0f, nullptr, &Card);

		Card.HSplitTop(22.0f, &Line, &Card);
		Ui()->DoScrollbarOption(&m_SlAvoidLookahead, &g_Config.m_TcAvoidLookahead, &Line, "Скорость реакции", 2, 20, &CUi::ms_LinearScrollbarScale, 0u, "");
		Card.HSplitTop(6.0f, nullptr, &Card);

		Card.HSplitTop(22.0f, &Line, &Card);
		Ui()->DoScrollbarOption(&m_SlAvoidMinSpeed, &g_Config.m_TcAvoidMinSpeed, &Line, "Чувствительность", 0, 400, &CUi::ms_LinearScrollbarScale, 0u, "");
		Card.HSplitTop(6.0f, nullptr, &Card);

		Card.HSplitTop(22.0f, &Line, &Card);
		Ui()->DoScrollbarOption(&m_SlAvoidHold, &g_Config.m_TcAvoidHoldMs, &Line, "Плавность", 40, 600, &CUi::ms_LinearScrollbarScale, 0u, "ms");
		Card.HSplitTop(6.0f, nullptr, &Card);

		Card.HSplitTop(22.0f, &Line, &Card);
		Ui()->DoScrollbarOption(&m_SlAvoidCooldown, &g_Config.m_TcAvoidCooldownMs, &Line, "Пауза после", 0, 400, &CUi::ms_LinearScrollbarScale, 0u, "ms");
	}

	// —— Hook card ——
	{
		CUIRect Card = RightCard;
		DrawCardHeader(Card, "ХУК АСИСТ");

		CUIRect Line;
		Card.HSplitTop(22.0f, &Line, &Card);
		if(GameClient()->m_Menus.DoButton_CheckBox(&m_BtnHook, "Включено", g_Config.m_TcHookAssist, &Line))
			g_Config.m_TcHookAssist = !g_Config.m_TcHookAssist;
		Card.HSplitTop(8.0f, nullptr, &Card);

		Card.HSplitTop(22.0f, &Line, &Card);
		Ui()->DoScrollbarOption(&m_SlHookRadius, &g_Config.m_TcHookRadius, &Line, "Дистанция", 24, 240, &CUi::ms_LinearScrollbarScale, 0u, "px");
		Card.HSplitTop(6.0f, nullptr, &Card);

		Card.HSplitTop(22.0f, &Line, &Card);
		Ui()->DoScrollbarOption(&m_SlHookPull, &g_Config.m_TcHookPullFactor, &Line, "Порог натяжения", 10, 100, &CUi::ms_LinearScrollbarScale, 0u, "%");
		Card.HSplitTop(6.0f, nullptr, &Card);

		Card.HSplitTop(22.0f, &Line, &Card);
		Ui()->DoScrollbarOption(&m_SlHookHold, &g_Config.m_TcHookHoldMs, &Line, "Задержка отпускания", 50, 1500, &CUi::ms_LinearScrollbarScale, 0u, "ms");
		Card.HSplitTop(10.0f, nullptr, &Card);

		Card.HSplitTop(22.0f, &Line, &Card);
		if(GameClient()->m_Menus.DoButton_CheckBox(&m_BtnAlert, "Показывать алерт", g_Config.m_TcFreezeShowAlert, &Line))
			g_Config.m_TcFreezeShowAlert = !g_Config.m_TcFreezeShowAlert;
		Card.HSplitTop(6.0f, nullptr, &Card);

		Card.HSplitTop(22.0f, &Line, &Card);
		Ui()->DoScrollbarOption(&m_SlOpacity, &g_Config.m_TcFreezeOpacity, &Line, "Прозрачность алерта", 20, 100, &CUi::ms_LinearScrollbarScale, 0u, "%");
		Card.HSplitTop(6.0f, nullptr, &Card);

		Card.HSplitTop(22.0f, &Line, &Card);
		if(GameClient()->m_Menus.DoButton_CheckBox(&m_BtnMarker, "Маркер угрозы", g_Config.m_TcFreezeDrawMarker, &Line))
			g_Config.m_TcFreezeDrawMarker = !g_Config.m_TcFreezeDrawMarker;
	}

	// Footer bar
	Main.HSplitTop(10.0f, nullptr, &Main);
	CUIRect Footer;
	Main.HSplitBottom(34.0f, &Main, &Footer);
	Footer.Draw(ColorRGBA(0.08f, 0.07f, 0.12f, 0.9f), IGraphics::CORNER_ALL, 8.0f);
	Footer.Margin(6.0f, &Footer);
	CUIRect CloseBtn, Info;
	Footer.VSplitRight(120.0f, &Info, &CloseBtn);
	Info.VMargin(8.0f, &Info);
	Ui()->DoLabel(&Info, "Мышь: UI режим  ·  модули независимы", 10.0f, TEXTALIGN_ML);
	if(GameClient()->m_Menus.DoButton_Menu(&m_BtnClose, "Закрыть", 0, &CloseBtn))
		SetMenuOpen(false);
}

void CFreezeAssist::OnRender()
{
	const int State = Client()->State();
	if(State == IClient::STATE_QUITTING || State == IClient::STATE_RESTARTING)
		return;

	// Keep absolute mouse while menu open (engine may reset relative each frame)
	if(m_MenuOpen && m_MouseUnlocked)
	{
		Input()->MouseModeAbsolute();
	}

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

	if(State != IClient::STATE_ONLINE && State != IClient::STATE_DEMOPLAYBACK)
		return;

	// World-space threat marker (before UI map)
	if(State == IClient::STATE_ONLINE)
		RenderThreatMarker();

	if(!g_Config.m_TcFreezeShowAlert)
		return;
	if(!m_AvoidActive && !m_HookActive && !m_HookJustReleased)
		return;

	const float Alpha = std::max(0.2f, std::min(1.f, g_Config.m_TcFreezeOpacity / 100.f));
	const CUIRect Screen = *Ui()->Screen();
	Ui()->MapScreen();
	RenderAlert(Screen, Alpha);
}
