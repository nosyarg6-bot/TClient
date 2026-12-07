/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#include "controls.h"

#include <base/math.h>
#include <base/time.h>
#include <base/vmath.h>

#include <engine/client.h>
#include <engine/shared/config.h>

#include <generated/protocol.h>

#include <game/client/components/camera.h>
#include <game/client/components/chat.h>
#include <game/client/components/menus.h>
#include <game/client/components/scoreboard.h>
#include <game/client/gameclient.h>
#include <game/collision.h>

CControls::CControls()
{
	mem_zero(&m_aLastData, sizeof(m_aLastData));
	std::fill(std::begin(m_aMousePos), std::end(m_aMousePos), vec2(0.0f, 0.0f));
	std::fill(std::begin(m_aMousePosOnAction), std::end(m_aMousePosOnAction), vec2(0.0f, 0.0f));
	std::fill(std::begin(m_aTargetPos), std::end(m_aTargetPos), vec2(0.0f, 0.0f));
	std::fill(std::begin(m_aMouseInputType), std::end(m_aMouseInputType), EMouseInputType::ABSOLUTE);
}

void CControls::OnReset()
{
	ResetInput(0);
	ResetInput(1);

	for(int &AmmoCount : m_aAmmoCount)
		AmmoCount = 0;

	m_LastSendTime = 0;
}

void CControls::ResetInput(int Dummy)
{
	m_aLastData[Dummy].m_Direction = 0;
	// simulate releasing the fire button
	if((m_aLastData[Dummy].m_Fire & 1) != 0)
		m_aLastData[Dummy].m_Fire++;
	m_aLastData[Dummy].m_Fire &= INPUT_STATE_MASK;
	m_aLastData[Dummy].m_Jump = 0;
	m_aInputData[Dummy] = m_aLastData[Dummy];

	m_aInputDirectionLeft[Dummy] = 0;
	m_aInputDirectionRight[Dummy] = 0;
}

void CControls::OnPlayerDeath()
{
	for(int &AmmoCount : m_aAmmoCount)
		AmmoCount = 0;
}

struct CInputState
{
	CControls *m_pControls;
	int *m_apVariables[NUM_DUMMIES];
};

void CControls::ConKeyInputState(IConsole::IResult *pResult, void *pUserData)
{
	CInputState *pState = (CInputState *)pUserData;

	if(pState->m_pControls->GameClient()->m_GameInfo.m_BugDDRaceInput && pState->m_pControls->GameClient()->m_Snap.m_SpecInfo.m_Active)
		return;

	*pState->m_apVariables[g_Config.m_ClDummy] = pResult->GetInteger(0);
}

void CControls::ConKeyInputCounter(IConsole::IResult *pResult, void *pUserData)
{
	CInputState *pState = (CInputState *)pUserData;

	if((pState->m_pControls->GameClient()->m_GameInfo.m_BugDDRaceInput && pState->m_pControls->GameClient()->m_Snap.m_SpecInfo.m_Active) || pState->m_pControls->GameClient()->m_Spectator.IsActive())
		return;

	int *pVariable = pState->m_apVariables[g_Config.m_ClDummy];
	if(((*pVariable) & 1) != pResult->GetInteger(0))
		(*pVariable)++;
	*pVariable &= INPUT_STATE_MASK;
}

struct CInputSet
{
	CControls *m_pControls;
	int *m_apVariables[NUM_DUMMIES];
	int m_Value;
};

void CControls::ConKeyInputSet(IConsole::IResult *pResult, void *pUserData)
{
	CInputSet *pSet = (CInputSet *)pUserData;
	if(pResult->GetInteger(0))
	{
		*pSet->m_apVariables[g_Config.m_ClDummy] = pSet->m_Value;
	}
}

void CControls::ConKeyInputNextPrevWeapon(IConsole::IResult *pResult, void *pUserData)
{
	CInputSet *pSet = (CInputSet *)pUserData;
	ConKeyInputCounter(pResult, pSet);
	pSet->m_pControls->m_aInputData[g_Config.m_ClDummy].m_WantedWeapon = 0;
}

void CControls::OnConsoleInit()
{
	// game commands
	{
		static CInputState s_State = {this, {&m_aInputDirectionLeft[0], &m_aInputDirectionLeft[1]}};
		Console()->Register("+left", "", CFGFLAG_CLIENT, ConKeyInputState, &s_State, "Move left");
	}
	{
		static CInputState s_State = {this, {&m_aInputDirectionRight[0], &m_aInputDirectionRight[1]}};
		Console()->Register("+right", "", CFGFLAG_CLIENT, ConKeyInputState, &s_State, "Move right");
	}
	{
		static CInputState s_State = {this, {&m_aInputData[0].m_Jump, &m_aInputData[1].m_Jump}};
		Console()->Register("+jump", "", CFGFLAG_CLIENT, ConKeyInputState, &s_State, "Jump");
	}
	{
		static CInputState s_State = {this, {&m_aInputData[0].m_Hook, &m_aInputData[1].m_Hook}};
		Console()->Register("+hook", "", CFGFLAG_CLIENT, ConKeyInputState, &s_State, "Hook");
	}
	{
		static CInputState s_State = {this, {&m_aInputData[0].m_Fire, &m_aInputData[1].m_Fire}};
		Console()->Register("+fire", "", CFGFLAG_CLIENT, ConKeyInputCounter, &s_State, "Fire");
	}
	{
		static CInputState s_State = {this, {&m_aShowHookColl[0], &m_aShowHookColl[1]}};
		Console()->Register("+showhookcoll", "", CFGFLAG_CLIENT, ConKeyInputState, &s_State, "Show Hook Collision");
	}

	{
		static CInputSet s_Set = {this, {&m_aInputData[0].m_WantedWeapon, &m_aInputData[1].m_WantedWeapon}, 1};
		Console()->Register("+weapon1", "", CFGFLAG_CLIENT, ConKeyInputSet, &s_Set, "Switch to hammer");
	}
	{
		static CInputSet s_Set = {this, {&m_aInputData[0].m_WantedWeapon, &m_aInputData[1].m_WantedWeapon}, 2};
		Console()->Register("+weapon2", "", CFGFLAG_CLIENT, ConKeyInputSet, &s_Set, "Switch to gun");
	}
	{
		static CInputSet s_Set = {this, {&m_aInputData[0].m_WantedWeapon, &m_aInputData[1].m_WantedWeapon}, 3};
		Console()->Register("+weapon3", "", CFGFLAG_CLIENT, ConKeyInputSet, &s_Set, "Switch to shotgun");
	}
	{
		static CInputSet s_Set = {this, {&m_aInputData[0].m_WantedWeapon, &m_aInputData[1].m_WantedWeapon}, 4};
		Console()->Register("+weapon4", "", CFGFLAG_CLIENT, ConKeyInputSet, &s_Set, "Switch to grenade");
	}
	{
		static CInputSet s_Set = {this, {&m_aInputData[0].m_WantedWeapon, &m_aInputData[1].m_WantedWeapon}, 5};
		Console()->Register("+weapon5", "", CFGFLAG_CLIENT, ConKeyInputSet, &s_Set, "Switch to laser");
	}

	{
		static CInputSet s_Set = {this, {&m_aInputData[0].m_NextWeapon, &m_aInputData[1].m_NextWeapon}, 0};
		Console()->Register("+nextweapon", "", CFGFLAG_CLIENT, ConKeyInputNextPrevWeapon, &s_Set, "Switch to next weapon");
	}
	{
		static CInputSet s_Set = {this, {&m_aInputData[0].m_PrevWeapon, &m_aInputData[1].m_PrevWeapon}, 0};
		Console()->Register("+prevweapon", "", CFGFLAG_CLIENT, ConKeyInputNextPrevWeapon, &s_Set, "Switch to previous weapon");
	}
}

void CControls::OnMessage(int Msg, void *pRawMsg)
{
	if(Msg == NETMSGTYPE_SV_WEAPONPICKUP)
	{
		CNetMsg_Sv_WeaponPickup *pMsg = (CNetMsg_Sv_WeaponPickup *)pRawMsg;
		if(g_Config.m_ClAutoswitchWeapons)
			m_aInputData[g_Config.m_ClDummy].m_WantedWeapon = pMsg->m_Weapon + 1;
		// We don't really know ammo count, until we'll switch to that weapon, but any non-zero count will suffice here
		m_aAmmoCount[maximum(0, pMsg->m_Weapon % NUM_WEAPONS)] = 10;
	}
}

// ---- Training aim-snap trajectory solver ----
// Only ever targets your own dummy. Simulates the shot the way the server does and only
// snaps if the shot can actually reach the dummy (including laser/shotgun wall bounces
// and curved gun/grenade paths). If nothing can reach it, no snap happens.

static constexpr float AIMSNAP_TEE_RADIUS = 28.0f;
static constexpr int AIMSNAP_MAX_SEARCH_BOUNCES = 4;

// parameter along A->B of the closest approach to P, or -1 if it never comes within Radius
static float SegmentHitT(vec2 A, vec2 B, vec2 P, float Radius)
{
	const vec2 AB = B - A;
	const float Len2 = dot(AB, AB);
	float t = Len2 > 0.0f ? dot(P - A, AB) / Len2 : 0.0f;
	t = std::clamp(t, 0.0f, 1.0f);
	return distance(A + AB * t, P) < Radius ? t : -1.0f;
}

static bool SegmentNearPoint(vec2 A, vec2 B, vec2 P, float Radius)
{
	const vec2 AB = B - A;
	const float Len2 = dot(AB, AB);
	float t = Len2 > 0.0f ? dot(P - A, AB) / Len2 : 0.0f;
	t = std::clamp(t, 0.0f, 1.0f);
	return distance(A + AB * t, P) < Radius;
}

// returns number of bounces used to reach Target, or -1 if it cannot reach it
static int SimulateLaser(const CCollision *pCollision, vec2 Pos, vec2 Dir, float Energy, int BounceNum, float BounceCost, vec2 Target)
{
	const vec2 Shooter = Pos;
	int Bounces = 0;
	bool ZeroLast = false;
	const int MaxBounces = minimum(BounceNum, AIMSNAP_MAX_SEARCH_BOUNCES);
	while(Energy >= 0.0f)
	{
		vec2 Coll, Before;
		const vec2 To = Pos + Dir * Energy;
		const int Res = pCollision->IntersectLine(Pos, To, &Coll, &Before);
		const vec2 SegEnd = Res ? Before : To;
		const float TargetT = SegmentHitT(Pos, SegEnd, Target, AIMSNAP_TEE_RADIUS);
		// after a bounce the laser can hit the shooter, which stops it
		const float SelfT = Bounces > 0 ? SegmentHitT(Pos, SegEnd, Shooter, AIMSNAP_TEE_RADIUS) : -1.0f;
		if(SelfT >= 0.0f && (TargetT < 0.0f || SelfT < TargetT))
			return -1;
		if(TargetT >= 0.0f)
			return Bounces;
		if(!Res)
			return -1;

		vec2 TempPos = Before;
		vec2 TempDir = Dir * 4.0f;
		pCollision->MovePoint(&TempPos, &TempDir, 1.0f, nullptr);
		const float Dist = distance(Pos, TempPos);
		if(Dist == 0.0f && ZeroLast)
			return -1;
		ZeroLast = Dist == 0.0f;
		Pos = TempPos;
		Dir = normalize(TempDir);
		Energy -= Dist + BounceCost;
		Bounces++;
		if(Bounces > MaxBounces)
			return -1;
	}
	return -1;
}

static bool SimulateProjectile(const CCollision *pCollision, vec2 CharPos, vec2 Dir, float Curvature, float Speed, float Lifetime, vec2 Target, bool Explodes)
{
	const vec2 Start = CharPos + Dir * AIMSNAP_TEE_RADIUS * 0.75f;
	const int Ticks = maximum(1, (int)(Lifetime * SERVER_TICK_SPEED));
	vec2 Prev = Start;
	for(int Tick = 1; Tick <= Ticks; Tick++)
	{
		const vec2 Cur = CalcPos(Start, Dir, Curvature, Speed, Tick / (float)SERVER_TICK_SPEED);
		vec2 Coll, Before;
		const bool Hit = pCollision->IntersectLine(Prev, Cur, &Coll, &Before);
		if(SegmentNearPoint(Prev, Hit ? Coll : Cur, Target, AIMSNAP_TEE_RADIUS + 6.0f))
			return true;
		if(Hit)
			return Explodes && distance(Coll, Target) < 80.0f;
		Prev = Cur;
	}
	return false;
}

// Cost of a shot direction: -1 = cannot reach, otherwise lower is better (number of bounces)
static int ShotCost(const CCollision *pCollision, const CTuningParams &Tuning, int Weapon, vec2 From, vec2 Dir, vec2 Target)
{
	switch(Weapon)
	{
	case WEAPON_LASER:
	case WEAPON_SHOTGUN:
		return SimulateLaser(pCollision, From, Dir, Tuning.m_LaserReach, Tuning.m_LaserBounceNum, Tuning.m_LaserBounceCost, Target);
	case WEAPON_GUN:
		return SimulateProjectile(pCollision, From, Dir, Tuning.m_GunCurvature, Tuning.m_GunSpeed, Tuning.m_GunLifetime, Target, false) ? 0 : -1;
	case WEAPON_GRENADE:
		return SimulateProjectile(pCollision, From, Dir, Tuning.m_GrenadeCurvature, Tuning.m_GrenadeSpeed, Tuning.m_GrenadeLifetime, Target, true) ? 0 : -1;
	case WEAPON_HAMMER:
	{
		// hammer can't go through walls
		const vec2 HammerStart = From + Dir * AIMSNAP_TEE_RADIUS * 0.75f;
		return pCollision->IntersectLine(HammerStart, Target, nullptr, nullptr) ? -1 : 0;
	}
	default:
		return 0;
	}
}

// Find the best direction to hit Target: the direct line if it works, otherwise the
// reachable direction with the fewest bounces, closest to the direct angle, aimed at the
// middle of its hit window so small movement doesn't make it miss.
static bool FindShotDirection(const CCollision *pCollision, const CTuningParams &Tuning, int Weapon, vec2 From, vec2 Target, vec2 &OutDir)
{
	const vec2 Direct = normalize(Target - From);
	const bool CanBounceOrCurve = Weapon == WEAPON_LASER || Weapon == WEAPON_SHOTGUN || Weapon == WEAPON_GUN || Weapon == WEAPON_GRENADE;
	const bool Curved = Weapon == WEAPON_GUN || Weapon == WEAPON_GRENADE;

	// straight weapons: direct line first
	if(!Curved && ShotCost(pCollision, Tuning, Weapon, From, Direct, Target) == 0)
	{
		OutDir = Direct;
		return true;
	}
	if(!CanBounceOrCurve)
		return false;

	const float DirectAngle = angle(Direct);
	constexpr int Steps = 720; // 0.5 degree
	int aCost[Steps];
	for(int i = 0; i < Steps; i++)
	{
		const float a = DirectAngle + (i < Steps / 2 ? i : i - Steps) * (2.0f * pi / Steps);
		aCost[i] = ShotCost(pCollision, Tuning, Weapon, From, direction(a), Target);
	}

	// group contiguous windows (wrapping) with the same cost and pick the best one
	int BestCost = -1;
	float BestMid = 0.0f;
	float BestOffset = 1e9f;
	for(int i = 0; i < Steps; i++)
	{
		const int Cost = aCost[i];
		if(Cost < 0 || aCost[(i + Steps - 1) % Steps] == Cost)
			continue; // not a window start
		int Len = 1;
		while(Len < Steps && aCost[(i + Len) % Steps] == Cost)
			Len++;
		// signed step index of the window middle relative to the direct angle
		float Mid = i + (Len - 1) / 2.0f;
		if(Mid >= Steps)
			Mid -= Steps;
		if(Mid >= Steps / 2)
			Mid -= Steps;
		const float Offset = absolute(Mid);
		if(BestCost < 0 || Cost < BestCost || (Cost == BestCost && Offset < BestOffset))
		{
			BestCost = Cost;
			BestMid = Mid;
			BestOffset = Offset;
		}
	}
	if(BestCost < 0)
	{
		// every direction hits (open area); for curved weapons use the closest arc to direct
		if(aCost[0] >= 0)
		{
			OutDir = Direct;
			return true;
		}
		return false;
	}
	OutDir = direction(DirectAngle + BestMid * (2.0f * pi / Steps));
	return true;
}

// Aim at the player (any client, not just own dummy) whose position is closest to the
// direction the cursor is facing and can be reached by a shot. Skips self.
bool CControls::GetDummyAimOffset(vec2 &Out)
{
	if(!g_Config.m_TcAimDummy)
		return false;
	const CNetObj_Character *pLocalChar = GameClient()->m_Snap.m_pLocalCharacter;
	if(GameClient()->m_Snap.m_SpecInfo.m_Active || !pLocalChar)
		return false;

	// reuse a recent solution so holding fire during reload doesn't re-solve every tick
	const int64_t Now = time_get();
	if(m_DummyAimCacheValid && Now < m_DummyAimCacheTime + time_freq() / 20)
	{
		Out = m_DummyAimCache;
		return true;
	}

	const int Self = g_Config.m_ClDummy;
	const int SelfClientId = GameClient()->m_Snap.m_LocalClientId;
	const vec2 LocalPos = GameClient()->m_LocalCharacterPos;
	const vec2 CurrentAim = m_aMousePos[Self];
	const float CurrentLen = length(CurrentAim);
	const vec2 CurrentDir = CurrentLen > 0.0001f ? CurrentAim / CurrentLen : vec2(1.0f, 0.0f);
	const int Weapon = pLocalChar->m_Weapon;
	const CTuningParams &Tuning = GameClient()->m_aTuning[Self];

	bool Found = false;
	float BestDot = -2.0f;
	for(int ClientId = 0; ClientId < MAX_CLIENTS; ClientId++)
	{
		if(ClientId == SelfClientId)
			continue;
		if(!GameClient()->m_Snap.m_aCharacters[ClientId].m_Active)
			continue;
		if(GameClient()->m_aClients[ClientId].m_Paused || GameClient()->m_aClients[ClientId].m_Spec)
			continue;
		const vec2 TargetPos = GameClient()->m_aClients[ClientId].m_RenderPos;

		// target velocity from snap (units/tick, same as fixed-point physics)
		const CNetObj_Character &CurSnap = GameClient()->m_Snap.m_aCharacters[ClientId].m_Cur;
		// VelX/VelY are stored as 1/256 units per tick in the snap
		const vec2 SnapVel = vec2(CurSnap.m_VelX, CurSnap.m_VelY) / 256.0f;

		// iterative leading: estimate flight time, offset target, repeat to converge
		vec2 LeadPos = TargetPos;
		for(int Iter = 0; Iter < 4; Iter++)
		{
			float FlightTime = 0.0f;
			if(Weapon == WEAPON_GUN)
			{
				const float Dist = distance(LocalPos, LeadPos);
				FlightTime = Dist / (Tuning.m_GunSpeed > 0.0001f ? Tuning.m_GunSpeed : 2200.0f);
			}
			else if(Weapon == WEAPON_GRENADE)
			{
				const float Dist = distance(LocalPos, LeadPos);
				FlightTime = Dist / (Tuning.m_GrenadeSpeed > 0.0001f ? Tuning.m_GrenadeSpeed : 1500.0f);
			}
			else if(Weapon == WEAPON_LASER || Weapon == WEAPON_SHOTGUN)
			{
				// For laser/shotgun, find the actual wall-bounce path to the led position,
				// then derive bounce count from that path — straight-line direction is wrong
				// for bounced shots.
				vec2 BounceDir;
				if(FindShotDirection(Collision(), Tuning, Weapon, LocalPos, LeadPos, BounceDir))
				{
					const int Bounces = ShotCost(Collision(), Tuning, Weapon, LocalPos, BounceDir, LeadPos);
					if(Bounces > 0)
						FlightTime = Bounces * (Tuning.m_LaserBounceDelay / 1000.0f);
					// 0 bounces = direct hit, same tick, no lead needed
				}
				// if no path found yet, stay on current LeadPos and try again next iter
			}
			// hammer: instant
			if(FlightTime < 0.001f)
				break;
			LeadPos = TargetPos + SnapVel * (FlightTime * SERVER_TICK_SPEED);
		}

		const vec2 Offset = LeadPos - LocalPos;
		const float Len = length(Offset);
		if(Len < 0.0001f)
			continue;
		const float Dot = dot(Offset / Len, CurrentDir);
		if(Dot <= BestDot)
			continue;
		vec2 ShotDir;
		if(!FindShotDirection(Collision(), Tuning, Weapon, LocalPos, LeadPos, ShotDir))
		{
			// fall back to unled position if led position is unreachable
			if(!FindShotDirection(Collision(), Tuning, Weapon, LocalPos, TargetPos, ShotDir))
				continue;
		}
		BestDot = Dot;
		Out = ShotDir * 4096.0f;
		Found = true;
	}

	m_DummyAimCacheValid = Found;
	m_DummyAimCacheTime = Now;
	if(Found)
	{
		m_DummyAimCache = Out;
		m_DummyAimLastResult = 1;
	}
	else
		m_DummyAimLastResult = -1;
	m_DummyAimLastResultTime = Now;
	return Found;
}

// true if the fire counter went through a new press between Last and New
static bool FirePressed(int Last, int New)
{
	const int Diff = New - Last;
	return Diff > 0 && ((Last & 1) == 0 || Diff >= 2);
}

int CControls::SnapInput(int *pData)
{
	// update player state
	if(GameClient()->m_Chat.IsActive())
		m_aInputData[g_Config.m_ClDummy].m_PlayerFlags = PLAYERFLAG_CHATTING;
	else if(GameClient()->m_Menus.IsActive())
		m_aInputData[g_Config.m_ClDummy].m_PlayerFlags = PLAYERFLAG_IN_MENU;
	else
		m_aInputData[g_Config.m_ClDummy].m_PlayerFlags = PLAYERFLAG_PLAYING;

	if(GameClient()->m_Scoreboard.IsActive())
		m_aInputData[g_Config.m_ClDummy].m_PlayerFlags |= PLAYERFLAG_SCOREBOARD;

	if(Client()->ServerCapAnyPlayerFlag() && GameClient()->m_Controls.m_aShowHookColl[g_Config.m_ClDummy])
		m_aInputData[g_Config.m_ClDummy].m_PlayerFlags |= PLAYERFLAG_AIM;

	if(Client()->ServerCapAnyPlayerFlag() && GameClient()->m_Camera.CamType() == CCamera::CAMTYPE_SPEC)
		m_aInputData[g_Config.m_ClDummy].m_PlayerFlags |= PLAYERFLAG_SPEC_CAM;

	switch(m_aMouseInputType[g_Config.m_ClDummy])
	{
	case CControls::EMouseInputType::AUTOMATED:
		m_aInputData[g_Config.m_ClDummy].m_PlayerFlags |= PLAYERFLAG_INPUT_ABSOLUTE;
		break;
	case CControls::EMouseInputType::ABSOLUTE:
		m_aInputData[g_Config.m_ClDummy].m_PlayerFlags |= PLAYERFLAG_INPUT_ABSOLUTE | PLAYERFLAG_INPUT_MANUAL;
		break;
	case CControls::EMouseInputType::RELATIVE:
		m_aInputData[g_Config.m_ClDummy].m_PlayerFlags |= PLAYERFLAG_INPUT_MANUAL;
		break;
	}

	// TClient
	if(g_Config.m_TcHideChatBubbles && Client()->RconAuthed())
		for(auto &InputData : m_aInputData)
			InputData.m_PlayerFlags &= ~PLAYERFLAG_CHATTING;

	if(g_Config.m_TcNameplatePingCircle)
		for(auto &InputData : m_aInputData)
			InputData.m_PlayerFlags |= PLAYERFLAG_SCOREBOARD;

	bool Send = m_aLastData[g_Config.m_ClDummy].m_PlayerFlags != m_aInputData[g_Config.m_ClDummy].m_PlayerFlags;

	m_aLastData[g_Config.m_ClDummy].m_PlayerFlags = m_aInputData[g_Config.m_ClDummy].m_PlayerFlags;

	// we freeze the input if chat or menu is activated
	if(!(m_aInputData[g_Config.m_ClDummy].m_PlayerFlags & PLAYERFLAG_PLAYING))
	{
		if(!GameClient()->m_GameInfo.m_BugDDRaceInput)
			ResetInput(g_Config.m_ClDummy);

		mem_copy(pData, &m_aInputData[g_Config.m_ClDummy], sizeof(m_aInputData[0]));

		// set the target anyway though so that we can keep seeing our surroundings,
		// even if chat or menu are activated
		vec2 Pos = GameClient()->m_Controls.m_aMousePos[g_Config.m_ClDummy];
		if(g_Config.m_TcScaleMouseDistance && !GameClient()->m_Snap.m_SpecInfo.m_Active)
		{
			const int MaxDistance = g_Config.m_ClDyncam ? g_Config.m_ClDyncamMaxDistance : g_Config.m_ClMouseMaxDistance;
			if(MaxDistance > 5 && MaxDistance < 1000) // Don't scale if angle bind or reduces precision
				Pos *= 1000.0f / (float)MaxDistance;
		}
		m_aInputData[g_Config.m_ClDummy].m_TargetX = (int)Pos.x;
		m_aInputData[g_Config.m_ClDummy].m_TargetY = (int)Pos.y;

		if(!m_aInputData[g_Config.m_ClDummy].m_TargetX && !m_aInputData[g_Config.m_ClDummy].m_TargetY)
			m_aInputData[g_Config.m_ClDummy].m_TargetX = 1;

		// send once a second just to be sure
		Send = Send || time_get() > m_LastSendTime + time_freq();
	}
	else
	{
		// TClient
		vec2 Pos;
		if(g_Config.m_ClSubTickAiming && m_aMousePosOnAction[g_Config.m_ClDummy] != vec2(0.0f, 0.0f))
		{
			Pos = GameClient()->m_Controls.m_aMousePosOnAction[g_Config.m_ClDummy];
			m_aMousePosOnAction[g_Config.m_ClDummy] = vec2(0.0f, 0.0f);
		}
		else
			Pos = GameClient()->m_Controls.m_aMousePos[g_Config.m_ClDummy];

		m_FastInputHookAction = false;
		m_FastInputFireAction = false;

		if(g_Config.m_TcScaleMouseDistance && !GameClient()->m_Snap.m_SpecInfo.m_Active)
		{
			const int MaxDistance = g_Config.m_ClDyncam ? g_Config.m_ClDyncamMaxDistance : g_Config.m_ClMouseMaxDistance;
			if(MaxDistance > 5 && MaxDistance < 1000) // Don't scale if angle bind or reduces precision
				Pos *= 1000.0f / (float)MaxDistance;
		}
		m_aInputData[g_Config.m_ClDummy].m_TargetX = (int)Pos.x;
		m_aInputData[g_Config.m_ClDummy].m_TargetY = (int)Pos.y;

		if(!m_aInputData[g_Config.m_ClDummy].m_TargetX && !m_aInputData[g_Config.m_ClDummy].m_TargetY)
			m_aInputData[g_Config.m_ClDummy].m_TargetX = 1;

		// TClient: training aim-snap. From a new fire press until the shot actually happens
		// (attack tick changes), or until fire is released, aim at the dummy; then go straight back
		// to the real cursor. Holding the aim until the shot covers clicks made while reloading,
		// where the server fires a few ticks later instead of on the click itself.
		{
			const int Self = g_Config.m_ClDummy;
			const CNetObj_Character *pLocalChar = GameClient()->m_Snap.m_pLocalCharacter;
			const bool Pressed = FirePressed(m_aLastData[Self].m_Fire, m_aInputData[Self].m_Fire);
			if(Pressed && pLocalChar)
			{
				m_DummyAimCacheValid = false;
				m_DummyAimPending = true;
				m_DummyAimAttackTick = pLocalChar->m_AttackTick;
				m_DummyAimStartTime = time_get();
			}
			else if(m_DummyAimPending)
			{
				const bool Released = (m_aInputData[Self].m_Fire & 1) == 0;
				const bool Fired = pLocalChar && pLocalChar->m_AttackTick != m_DummyAimAttackTick;
				const bool TimedOut = time_get() > m_DummyAimStartTime + time_freq() * 2;
				if(Released || Fired || TimedOut || !pLocalChar)
					m_DummyAimPending = false;
			}

			vec2 DummyOffset;
			if((Pressed || m_DummyAimPending) && GetDummyAimOffset(DummyOffset))
			{
				m_aInputData[Self].m_TargetX = (int)DummyOffset.x;
				m_aInputData[Self].m_TargetY = (int)DummyOffset.y;
				m_DummyAimSnapped = true;
			}
			else if(m_DummyAimSnapped)
			{
				m_DummyAimSnapped = false;
				m_ForceSendAfterSnap = true;
			}
		}

		// TClient: glitch tee. Aim angle is the only look-related value the server relays to
		// every other client each tick, so scrambling it makes your eyes snap around and your
		// body/feet flip on everyone's screen. Skipped while hook/fire are held or aim snap is
		// active, so hooks and shots still go where you point.
		{
			const int Self = g_Config.m_ClDummy;
			if(g_Config.m_TcGlitchTee != m_GlitchTeeLastState)
			{
				m_GlitchTeeLastState = g_Config.m_TcGlitchTee;
				GameClient()->m_Chat.SendChat(0, g_Config.m_TcGlitchTee ? "/emote surprise 99999" : "/emote normal");
			}
			const bool Busy = (m_aInputData[Self].m_Hook & 1) || (m_aInputData[Self].m_Fire & 1) || m_DummyAimSnapped || m_DummyAimPending;
			if(g_Config.m_TcGlitchTee && !Busy && GameClient()->m_Snap.m_pLocalCharacter)
			{
				// xorshift: cheap, no global RNG state touched
				m_GlitchTeeSeed ^= m_GlitchTeeSeed << 13;
				m_GlitchTeeSeed ^= m_GlitchTeeSeed >> 17;
				m_GlitchTeeSeed ^= m_GlitchTeeSeed << 5;
				const float Angle = (m_GlitchTeeSeed % 3600) * (2.0f * pi / 3600.0f);
				const float Len = 200.0f + (float)((m_GlitchTeeSeed >> 12) % 800);
				m_aInputData[Self].m_TargetX = (int)(std::cos(Angle) * Len);
				m_aInputData[Self].m_TargetY = (int)(std::sin(Angle) * Len);
				if(!m_aInputData[Self].m_TargetX && !m_aInputData[Self].m_TargetY)
					m_aInputData[Self].m_TargetX = 1;
				Send = true; // every tick, otherwise the jitter only goes out at 25 Hz
			}
		}

		// TClient: clamp mouse distance to 400 units so the server never records a suspiciously
		// large value (aim-snap internally uses 4096 as the shot direction magnitude, but the
		// server only uses the angle — the magnitude itself shouldn't be exposed).
		{
			const float Cx = (float)m_aInputData[g_Config.m_ClDummy].m_TargetX;
			const float Cy = (float)m_aInputData[g_Config.m_ClDummy].m_TargetY;
			const float Len = std::sqrt(Cx * Cx + Cy * Cy);
			if(Len > 400.0f)
			{
				const float Scale = 400.0f / Len;
				m_aInputData[g_Config.m_ClDummy].m_TargetX = (int)(Cx * Scale);
				m_aInputData[g_Config.m_ClDummy].m_TargetY = (int)(Cy * Scale);
				if(!m_aInputData[g_Config.m_ClDummy].m_TargetX && !m_aInputData[g_Config.m_ClDummy].m_TargetY)
					m_aInputData[g_Config.m_ClDummy].m_TargetX = 1;
			}
		}

		// set direction
		m_aInputData[g_Config.m_ClDummy].m_Direction = 0;
		if(m_aInputDirectionLeft[g_Config.m_ClDummy] && !m_aInputDirectionRight[g_Config.m_ClDummy])
			m_aInputData[g_Config.m_ClDummy].m_Direction = -1;
		if(!m_aInputDirectionLeft[g_Config.m_ClDummy] && m_aInputDirectionRight[g_Config.m_ClDummy])
			m_aInputData[g_Config.m_ClDummy].m_Direction = 1;

		// dummy copy moves
		if(g_Config.m_ClDummyCopyMoves)
		{
			CNetObj_PlayerInput *pDummyInput = &GameClient()->m_DummyInput;

			// Don't copy any input to dummy when spectating others
			if(!GameClient()->m_Snap.m_SpecInfo.m_Active || GameClient()->m_Snap.m_SpecInfo.m_SpectatorId < 0)
			{
				pDummyInput->m_Direction = m_aInputData[g_Config.m_ClDummy].m_Direction;
				pDummyInput->m_Hook = m_aInputData[g_Config.m_ClDummy].m_Hook;
				pDummyInput->m_Jump = m_aInputData[g_Config.m_ClDummy].m_Jump;
				pDummyInput->m_PlayerFlags = m_aInputData[g_Config.m_ClDummy].m_PlayerFlags;
				pDummyInput->m_TargetX = m_aInputData[g_Config.m_ClDummy].m_TargetX;
				pDummyInput->m_TargetY = m_aInputData[g_Config.m_ClDummy].m_TargetY;
				pDummyInput->m_WantedWeapon = m_aInputData[g_Config.m_ClDummy].m_WantedWeapon;

				if(!g_Config.m_ClDummyControl)
					pDummyInput->m_Fire += m_aInputData[g_Config.m_ClDummy].m_Fire - m_aLastData[g_Config.m_ClDummy].m_Fire;

				pDummyInput->m_NextWeapon += m_aInputData[g_Config.m_ClDummy].m_NextWeapon - m_aLastData[g_Config.m_ClDummy].m_NextWeapon;
				pDummyInput->m_PrevWeapon += m_aInputData[g_Config.m_ClDummy].m_PrevWeapon - m_aLastData[g_Config.m_ClDummy].m_PrevWeapon;
			}

			m_aInputData[!g_Config.m_ClDummy] = *pDummyInput;
		}

		if(g_Config.m_ClDummyControl)
		{
			CNetObj_PlayerInput *pDummyInput = &GameClient()->m_DummyInput;
			pDummyInput->m_Jump = g_Config.m_ClDummyJump;

			if(g_Config.m_ClDummyFire)
				pDummyInput->m_Fire = g_Config.m_ClDummyFire;
			else if((pDummyInput->m_Fire & 1) != 0)
				pDummyInput->m_Fire++;

			pDummyInput->m_Hook = g_Config.m_ClDummyHook;
		}

		// stress testing
		if(g_Config.m_DbgStress)
		{
			float t = Client()->LocalTime();
			mem_zero(&m_aInputData[g_Config.m_ClDummy], sizeof(m_aInputData[0]));

			m_aInputData[g_Config.m_ClDummy].m_Direction = ((int)t / 2) & 1;
			m_aInputData[g_Config.m_ClDummy].m_Jump = ((int)t);
			m_aInputData[g_Config.m_ClDummy].m_Fire = ((int)(t * 10));
			m_aInputData[g_Config.m_ClDummy].m_Hook = ((int)(t * 2)) & 1;
			m_aInputData[g_Config.m_ClDummy].m_WantedWeapon = ((int)t) % NUM_WEAPONS;
			m_aInputData[g_Config.m_ClDummy].m_TargetX = (int)(std::sin(t * 3) * 100.0f);
			m_aInputData[g_Config.m_ClDummy].m_TargetY = (int)(std::cos(t * 3) * 100.0f);
		}

		// check if we need to send input
		Send = Send || m_aInputData[g_Config.m_ClDummy].m_Direction != m_aLastData[g_Config.m_ClDummy].m_Direction;
		Send = Send || m_aInputData[g_Config.m_ClDummy].m_Jump != m_aLastData[g_Config.m_ClDummy].m_Jump;
		Send = Send || m_aInputData[g_Config.m_ClDummy].m_Fire != m_aLastData[g_Config.m_ClDummy].m_Fire;
		Send = Send || m_aInputData[g_Config.m_ClDummy].m_Hook != m_aLastData[g_Config.m_ClDummy].m_Hook;
		Send = Send || m_aInputData[g_Config.m_ClDummy].m_WantedWeapon != m_aLastData[g_Config.m_ClDummy].m_WantedWeapon;
		Send = Send || m_aInputData[g_Config.m_ClDummy].m_NextWeapon != m_aLastData[g_Config.m_ClDummy].m_NextWeapon;
		Send = Send || m_aInputData[g_Config.m_ClDummy].m_PrevWeapon != m_aLastData[g_Config.m_ClDummy].m_PrevWeapon;
		Send = Send || time_get() > m_LastSendTime + time_freq() / 25; // send at least 25 Hz
		Send = Send || m_DummyAimSnapped || m_ForceSendAfterSnap;
		m_ForceSendAfterSnap = false;
		Send = Send || (GameClient()->m_Snap.m_pLocalCharacter && GameClient()->m_Snap.m_pLocalCharacter->m_Weapon == WEAPON_NINJA && (m_aInputData[g_Config.m_ClDummy].m_Direction || m_aInputData[g_Config.m_ClDummy].m_Jump || m_aInputData[g_Config.m_ClDummy].m_Hook));
	}

	// copy and return size
	m_aLastData[g_Config.m_ClDummy] = m_aInputData[g_Config.m_ClDummy];

	if(!Send)
		return 0;

	m_LastSendTime = time_get();
	mem_copy(pData, &m_aInputData[g_Config.m_ClDummy], sizeof(m_aInputData[0]));
	return sizeof(m_aInputData[0]);
}

void CControls::OnRender()
{
	if(Client()->State() != IClient::STATE_ONLINE && Client()->State() != IClient::STATE_DEMOPLAYBACK)
		return;

	if(g_Config.m_ClAutoswitchWeaponsOutOfAmmo && !GameClient()->m_GameInfo.m_UnlimitedAmmo && GameClient()->m_Snap.m_pLocalCharacter)
	{
		// Keep track of ammo count, we know weapon ammo only when we switch to that weapon, this is tracked on server and protocol does not track that
		m_aAmmoCount[maximum(0, GameClient()->m_Snap.m_pLocalCharacter->m_Weapon % NUM_WEAPONS)] = GameClient()->m_Snap.m_pLocalCharacter->m_AmmoCount;
		// Autoswitch weapon if we're out of ammo
		if(m_aInputData[g_Config.m_ClDummy].m_Fire % 2 != 0 &&
			GameClient()->m_Snap.m_pLocalCharacter->m_AmmoCount == 0 &&
			GameClient()->m_Snap.m_pLocalCharacter->m_Weapon != WEAPON_HAMMER &&
			GameClient()->m_Snap.m_pLocalCharacter->m_Weapon != WEAPON_NINJA)
		{
			int Weapon;
			for(Weapon = WEAPON_LASER; Weapon > WEAPON_GUN; Weapon--)
			{
				if(Weapon == GameClient()->m_Snap.m_pLocalCharacter->m_Weapon)
					continue;
				if(m_aAmmoCount[Weapon] > 0)
					break;
			}
			if(Weapon != GameClient()->m_Snap.m_pLocalCharacter->m_Weapon)
				m_aInputData[g_Config.m_ClDummy].m_WantedWeapon = Weapon + 1;
		}
	}

	// update target pos
	if(GameClient()->m_Snap.m_pGameInfoObj && !GameClient()->m_Snap.m_SpecInfo.m_Active)
	{
		// make sure to compensate for smooth dyncam to ensure the cursor stays still in world space if zoomed
		vec2 DyncamOffsetDelta = GameClient()->m_Camera.m_DyncamTargetCameraOffset - GameClient()->m_Camera.m_aDyncamCurrentCameraOffset[g_Config.m_ClDummy];
		float Zoom = GameClient()->m_Camera.m_Zoom;
		m_aTargetPos[g_Config.m_ClDummy] = GameClient()->m_LocalCharacterPos + m_aMousePos[g_Config.m_ClDummy] - DyncamOffsetDelta + DyncamOffsetDelta / Zoom;
	}
	else if(GameClient()->m_Snap.m_SpecInfo.m_Active && GameClient()->m_Snap.m_SpecInfo.m_UsePosition)
	{
		m_aTargetPos[g_Config.m_ClDummy] = GameClient()->m_Snap.m_SpecInfo.m_Position + m_aMousePos[g_Config.m_ClDummy];
	}
	else
	{
		m_aTargetPos[g_Config.m_ClDummy] = m_aMousePos[g_Config.m_ClDummy];
	}
}

bool CControls::OnCursorMove(float x, float y, IInput::ECursorType CursorType)
{
	if(GameClient()->m_Snap.m_pGameInfoObj && (GameClient()->m_Snap.m_pGameInfoObj->m_GameStateFlags & GAMESTATEFLAG_PAUSED))
		return false;

	if(CursorType == IInput::CURSOR_JOYSTICK && g_Config.m_InpControllerAbsolute && GameClient()->m_Snap.m_pGameInfoObj && !GameClient()->m_Snap.m_SpecInfo.m_Active)
	{
		vec2 AbsoluteDirection;
		if(Input()->GetActiveJoystick()->Absolute(&AbsoluteDirection.x, &AbsoluteDirection.y))
		{
			m_aMousePos[g_Config.m_ClDummy] = AbsoluteDirection * GetMaxMouseDistance();
			GameClient()->m_Controls.m_aMouseInputType[g_Config.m_ClDummy] = CControls::EMouseInputType::ABSOLUTE;
		}
		return true;
	}

	float Factor = 1.0f;
	if(g_Config.m_ClDyncam && g_Config.m_ClDyncamMousesens)
	{
		Factor = g_Config.m_ClDyncamMousesens / 100.0f;
	}
	else
	{
		switch(CursorType)
		{
		case IInput::CURSOR_MOUSE:
			Factor = g_Config.m_InpMousesens / 100.0f;
			break;
		case IInput::CURSOR_JOYSTICK:
			Factor = g_Config.m_InpControllerSens / 100.0f;
			break;
		default:
			dbg_assert_failed("CControls::OnCursorMove CursorType %d", (int)CursorType);
		}
	}

	if(GameClient()->m_Snap.m_SpecInfo.m_Active && GameClient()->m_Snap.m_SpecInfo.m_SpectatorId < 0)
		Factor *= GameClient()->m_Camera.m_Zoom;

	m_aMousePos[g_Config.m_ClDummy] += vec2(x, y) * Factor;
	GameClient()->m_Controls.m_aMouseInputType[g_Config.m_ClDummy] = CControls::EMouseInputType::RELATIVE;
	ClampMousePos();
	return true;
}

void CControls::ClampMousePos()
{
	if(GameClient()->m_Snap.m_SpecInfo.m_Active && GameClient()->m_Snap.m_SpecInfo.m_SpectatorId < 0)
	{
		m_aMousePos[g_Config.m_ClDummy].x = std::clamp(m_aMousePos[g_Config.m_ClDummy].x, -201.0f * 32, (Collision()->GetWidth() + 201.0f) * 32.0f);
		m_aMousePos[g_Config.m_ClDummy].y = std::clamp(m_aMousePos[g_Config.m_ClDummy].y, -201.0f * 32, (Collision()->GetHeight() + 201.0f) * 32.0f);
	}
	else
	{
		const float MouseMin = GetMinMouseDistance();
		const float MouseMax = GetMaxMouseDistance();

		float MouseDistance = length(m_aMousePos[g_Config.m_ClDummy]);
		if(MouseDistance < 0.001f)
		{
			m_aMousePos[g_Config.m_ClDummy].x = 0.001f;
			m_aMousePos[g_Config.m_ClDummy].y = 0;
			MouseDistance = 0.001f;
		}
		if(MouseDistance < MouseMin)
			m_aMousePos[g_Config.m_ClDummy] = normalize_pre_length(m_aMousePos[g_Config.m_ClDummy], MouseDistance) * MouseMin;
		MouseDistance = length(m_aMousePos[g_Config.m_ClDummy]);
		if(MouseDistance > MouseMax)
			m_aMousePos[g_Config.m_ClDummy] = normalize_pre_length(m_aMousePos[g_Config.m_ClDummy], MouseDistance) * MouseMax;

		if(g_Config.m_TcLimitMouseToScreen)
		{
			float Width, Height;
			Graphics()->CalcScreenParams(Graphics()->ScreenAspect(), 1.0f, &Width, &Height);
			Height /= 2.0f;
			Width /= 2.0f;
			if(g_Config.m_TcLimitMouseToScreen == 2)
				Width = Height;
			m_aMousePos[g_Config.m_ClDummy].y = std::clamp(m_aMousePos[g_Config.m_ClDummy].y, -Height, Height);
			m_aMousePos[g_Config.m_ClDummy].x = std::clamp(m_aMousePos[g_Config.m_ClDummy].x, -Width, Width);
		}
	}
}

float CControls::GetMinMouseDistance() const
{
	return g_Config.m_ClDyncam ? g_Config.m_ClDyncamMinDistance : g_Config.m_ClMouseMinDistance;
}

float CControls::GetMaxMouseDistance() const
{
	float CameraMaxDistance = 200.0f;
	float FollowFactor = (g_Config.m_ClDyncam ? g_Config.m_ClDyncamFollowFactor : g_Config.m_ClMouseFollowfactor) / 100.0f;
	float DeadZone = g_Config.m_ClDyncam ? g_Config.m_ClDyncamDeadzone : g_Config.m_ClMouseDeadzone;
	float MaxDistance = g_Config.m_ClDyncam ? g_Config.m_ClDyncamMaxDistance : g_Config.m_ClMouseMaxDistance;
	return minimum((FollowFactor != 0 ? CameraMaxDistance / FollowFactor + DeadZone : MaxDistance), MaxDistance);
}

bool CControls::CheckNewInput()
{
	bool NewInput[2] = {};
	for(int Dummy = 0; Dummy < NUM_DUMMIES; Dummy++)
	{
		CNetObj_PlayerInput TestInput = m_aInputData[Dummy];
		if(Dummy == g_Config.m_ClDummy)
		{
			TestInput.m_Direction = 0;
			if(m_aInputDirectionLeft[Dummy] && !m_aInputDirectionRight[Dummy])
				TestInput.m_Direction = -1;
			if(!m_aInputDirectionLeft[Dummy] && m_aInputDirectionRight[Dummy])
				TestInput.m_Direction = 1;
		}

		if(m_aFastInput[Dummy].m_Direction != TestInput.m_Direction)
			NewInput[Dummy] = true;
		if(m_aFastInput[Dummy].m_Hook != TestInput.m_Hook)
			NewInput[Dummy] = true;
		if(m_aFastInput[Dummy].m_Fire != TestInput.m_Fire)
			NewInput[Dummy] = true;
		if(m_aFastInput[Dummy].m_Jump != TestInput.m_Jump)
			NewInput[Dummy] = true;
		if(m_aFastInput[Dummy].m_NextWeapon != TestInput.m_NextWeapon)
			NewInput[Dummy] = true;
		if(m_aFastInput[Dummy].m_PrevWeapon != TestInput.m_PrevWeapon)
			NewInput[Dummy] = true;
		if(m_aFastInput[Dummy].m_WantedWeapon != TestInput.m_WantedWeapon)
			NewInput[Dummy] = true;

		bool SetMousePos = false;
		// We need to be careful about how we manage the mouse position to avoid mispredicted hooks and fires
		// on the first tick that they activate before we know what mouse position we actually sent to the server
		if(Dummy == g_Config.m_ClDummy)
		{
			if(m_aFastInput[Dummy].m_Hook == 0 && TestInput.m_Hook == 1)
			{
				m_FastInputHookAction = true;
				SetMousePos = true;
			}
			if(m_aFastInput[Dummy].m_Fire != TestInput.m_Fire && TestInput.m_Fire % 2 == 1)
			{
				m_FastInputFireAction = true;
				SetMousePos = true;
			}
			if(!m_FastInputHookAction && !m_FastInputFireAction)
			{
				SetMousePos = true;
			}
		}

		if(SetMousePos)
		{
			TestInput.m_TargetX = (int)m_aMousePos[Dummy].x;
			TestInput.m_TargetY = (int)m_aMousePos[Dummy].y;

			// TClient: predict the aim-snap shot toward the dummy too
			vec2 DummyOffset;
			if(Dummy == g_Config.m_ClDummy && (FirePressed(m_aFastInput[Dummy].m_Fire, TestInput.m_Fire) || m_DummyAimPending) && GetDummyAimOffset(DummyOffset))
			{
				TestInput.m_TargetX = (int)DummyOffset.x;
				TestInput.m_TargetY = (int)DummyOffset.y;
			}
		}
		else
		{
			TestInput.m_TargetX = m_aFastInput[Dummy].m_TargetX;
			TestInput.m_TargetY = m_aFastInput[Dummy].m_TargetY;
		}

		m_aFastInput[Dummy] = TestInput;
	}

	if(NewInput[0] || NewInput[1])
		return true;
	else
		return false;
}
