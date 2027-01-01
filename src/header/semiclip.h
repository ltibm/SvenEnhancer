#pragma once
#include <svenenhancer.h>
#include <pm_defs.h>
static edict_t* startEdict;
static edict_t* maxEdict;
static edict_t* nullEdict;
static bool g_bNotActive = false;
#define FLOAT_CROUCH			30.0f
#define GET_DISTANCE(a,b)		((a - b).Length2D())
#define EDICT_NUM(e)			((edict_t *)(nullEdict + e))
#define NUM_FOR_EDICT(e)		((int)(e - nullEdict))
#define MIN_AMOUNT			100.0f

typedef struct semiclip_s
{
	bool dont;
	float diff[MAX_CLIENTS + 1];
	bool solid[MAX_CLIENTS + 1];
	bool crouch[MAX_CLIENTS + 1];
} semiclip_t;
typedef struct semiclipData_s
{
	float count = 0;

	float time = 0;
	float distance = 200;
	int team = 0;
	int crouch = 1;
	int effects = 1;
	int transparency = 120;

	int semiclip = 1;

} semiclipData_t;

static semiclipData_t semiclipData;
static semiclip_t g_pSemiclip[MAX_CLIENTS + 1];


static void SC_ServerActivate_Post(edict_t* pEdictList, int edictCount, int clientMax) {
	nullEdict = pEdictList;
	startEdict = pEdictList + 1;
	maxEdict = pEdictList + clientMax;
	memset(g_pSemiclip, 0, sizeof(g_pSemiclip));
	RETURN_META(MRES_IGNORED);
}
static void SC_ClientPutinServer_Post(edict_t* pEdict)
{
	if (!pEdict->pvPrivateData)
	{
		RETURN_META(MRES_IGNORED);
	}
	int host = NUM_FOR_EDICT(pEdict);
	memset(&g_pSemiclip[host], 0, sizeof(semiclip_t));
	RETURN_META(MRES_IGNORED);
}
static long SC_GET_COLLIDE(Vector a, Vector b)
{
	long abss = a.z - b.z;
	abss = abs(abss);
	return (abss < 96 && (a - b).Length2D() < 96);
}

static bool allowDontSolid(playermove_t* pmove, edict_t* pHost, int host, int j, bool hasMovingBrush)
{
	int ent;
	float fDiff;

	semiclip_t* a, * e;
	edict_t* pEntity;
	entvars_t* pevHost, * pevEnt;

	Vector entOrigin;
	Vector hostOrigin;

	ent = pmove->physents[j].player;

	a = &(g_pSemiclip[host]);
	e = &(g_pSemiclip[ent]);

	if (hasMovingBrush || a->dont)
	{
		return a->solid[ent] = false;
	}

	pHost = EDICT_NUM(host);
	pEntity = EDICT_NUM(ent);

	pevHost = &(pHost->v);
	pevEnt = &(pEntity->v);

	hostOrigin = pevHost->origin;
	entOrigin = pevEnt->origin;

	a->diff[ent] = GET_DISTANCE(hostOrigin, entOrigin);
	a->solid[ent] = (((semiclipData.effects || a->diff[ent] < semiclipData.distance) && !e->dont));

	if (semiclipData.crouch && a->solid[ent])
	{
		//fDiff = abs(a->diff[ent]);//abs(hostOrigin.z - entOrigin.z);
		long CL = hostOrigin.z - entOrigin.z;
		fDiff = abs(CL);

		if (fDiff < FLOAT_CROUCH && a->crouch[ent] && e->crouch[host])
		{
			a->crouch[ent] = false;
			e->crouch[host] = false;
		}

		if (((!a->crouch[ent] && (pevEnt->button & IN_DUCK || pevEnt->flags & FL_DUCKING) && pevHost->button & IN_DUCK) || (pevHost->flags & FL_ONGROUND != FL_ONGROUND || true)) && fDiff >= FLOAT_CROUCH)
		{
			a->crouch[ent] = true;
			e->crouch[host] = true;

			return a->solid[ent] = false;
		}
		else if ((pevHost->groundentity == pEntity || pevEnt->groundentity == pHost || fDiff >= FLOAT_CROUCH) && (a->crouch[ent] || e->crouch[host]))
		{
			return a->solid[ent] = false;
		}
	}
	return a->solid[ent];
}

static bool HasMovingBrush(playermove_t* pmove)
{
	for (int j = 0; j < pmove->numphysent; j++)
	{
		physent_t* ent = &pmove->physents[j];
		if (ent->player)
			continue; 
		int mt = ent->movetype;
		if (mt == MOVETYPE_PUSH || mt == MOVETYPE_PUSHSTEP)
		{
			return true;
		}
	}
	return false;
}
static void SC_PM_Move(playermove_t* pmove, int server)
{
	if (pmove->spectator || pmove->dead || pmove->deadflag != DEAD_NO)
	{
		RETURN_META(MRES_IGNORED);
	}

	int j;
	int host;
	int numphyspl = 0;
	int numphysent = -1;

	host = pmove->player_index + 1;
	edict_t* pHost = EDICT_NUM(host);

	for (j = 0; j < pmove->numphysent; ++j)
	{
		if (pmove->physents[++numphysent].player && ++numphyspl)
		{
			break;
		}
	}

	if (!numphyspl)
	{
		memset(&g_pSemiclip[host], 0, sizeof(semiclip_t));
	}
	bool hasMovingBrush = false; // HasMovingBrush(pmove);
	for (j = numphysent; j < pmove->numphysent; ++j)
		if (!pmove->physents[j].player || !allowDontSolid(pmove, pHost, host, j, hasMovingBrush))
			pmove->physents[numphysent++] = pmove->physents[j];


	// if the time from the beginning of the round was passed
	if (semiclipData.time && gpGlobals->time > semiclipData.count)
	{
		bool bCollide = false;
		bool needSolid = false;

		entvars_t* e;
		edict_t* pEntity;
		Vector hostOrigin;
		hostOrigin = pHost->v.origin;

		for (pEntity = startEdict, j = 1; pEntity <= maxEdict; pEntity++, j++)
		{
			e = &(pEntity->v);

			if (g_pSemiclip[j].dont || !pEntity->pvPrivateData || e->deadflag != DEAD_NO || e->health <= 0.0)
			{
				continue;
			}

			if (!bCollide && j != host
				&& SC_GET_COLLIDE(hostOrigin, e->origin))
				bCollide = true;

			needSolid = true;

			if (bCollide && needSolid)
				break;
		}

		// the last player should always have g_pSemiclip[host].dont = true
		if (!numphyspl || !bCollide)
			g_pSemiclip[host].dont = true;

		// if no players uses semiclip, so put callback NULL
		if (!needSolid)
		{
			g_bNotActive = true;
			//g_pFunctionTable->pfnPM_Move = NULL;
		}
	}
	pmove->numphysent = numphysent;
	RETURN_META(MRES_IGNORED);
}


static int SC_AddToFullPack(struct entity_state_s* state, int e, edict_t* ent, edict_t* host, int hostflags, int player, unsigned char* pSet)
{
	if (g_bNotActive || !host || !ent ||!player || ent == host)
		RETURN_META_VALUE(MRES_IGNORED, 1);

	int hostId = ENTINDEX(host);
	int entId = ENTINDEX(ent);

	if (hostId <= 0 || hostId > gpGlobals->maxClients)
		RETURN_META_VALUE(MRES_IGNORED, 1);

	if (entId <= 0 || entId > gpGlobals->maxClients)
		RETURN_META_VALUE(MRES_IGNORED, 1);
	semiclip_t* a = &g_pSemiclip[hostId];
	if (a->solid[entId])
	{
		state->solid = SOLID_NOT;
		if (semiclipData.transparency)
		{
			state->rendermode = kRenderTransAlpha;
			if (semiclipData.effects)
			{
				state->renderamt =
					(a->diff[entId] > MIN_AMOUNT)
					? a->diff[entId]
					: MIN_AMOUNT;
			}
			else
			{
				state->renderamt =semiclipData.transparency;
			}
		}
	}
	RETURN_META_VALUE(MRES_HANDLED, 1);
}