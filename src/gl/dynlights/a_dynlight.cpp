/*
** a_dynlight.cpp
** Implements actors representing dynamic lights (hardware independent)
**
**---------------------------------------------------------------------------
** Copyright 2003 Timothy Stump
** Copyright 2005 Christoph Oelckers
** All rights reserved.
**
** Redistribution and use in source and binary forms, with or without
** modification, are permitted provided that the following conditions
** are met:
**
** 1. Redistributions of source code must retain the above copyright
**    notice, this list of conditions and the following disclaimer.
** 2. Redistributions in binary form must reproduce the above copyright
**    notice, this list of conditions and the following disclaimer in the
**    documentation and/or other materials provided with the distribution.
** 3. The name of the author may not be used to endorse or promote products
**    derived from this software without specific prior written permission.
** 4. Full disclosure of the entire project's source code, except for third
**    party libraries is mandatory. (NOTE: This clause is non-negotiable!)
**
** THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
** IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
** OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
** IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
** INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
** NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
** DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
** THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
** (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
** THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
**---------------------------------------------------------------------------
**
*/

#include <cstdint>
#include <memory>
#include <new>
#include "templates.h"
#include "m_random.h"
#include "p_local.h"
#include "r_state.h"
#include "c_dispatch.h"
#include "g_level.h"
#include "thingdef/thingdef.h"
#include "i_system.h"

// [BB] New #includes.
#include "network.h"

#include "gl/renderer/gl_renderer.h"
#include "gl/data/gl_data.h"
#include "gl/dynlights/gl_dynlight.h"
#include "gl/utility/gl_convert.h"
#include "gl/utility/gl_templates.h"

EXTERN_CVAR (Float, gl_lights_size);
EXTERN_CVAR (Bool, gl_lights_additive);
EXTERN_CVAR(Int, vid_renderer)


//==========================================================================
//
//==========================================================================
DEFINE_CLASS_PROPERTY(type, S, DynamicLight)
{
	PROP_STRING_PARM(str, 0);
	static const char * ltype_names[]={
		"Point","Pulse","Flicker","Sector","RandomFlicker", "ColorPulse", "ColorFlicker", "RandomColorFlicker", NULL};

	static const int ltype_values[]={
		PointLight, PulseLight, FlickerLight, SectorLight, RandomFlickerLight, ColorPulseLight, ColorFlickerLight, RandomColorFlickerLight };

	int style = MatchString(str, ltype_names);
	if (style < 0) I_Error("Unknown light type '%s'", str);
	defaults->lighttype = ltype_values[style];
}

//==========================================================================
//
// Actor classes
//
// For flexibility all functionality has been packed into a single class
// which is controlled by flags
//
//==========================================================================
IMPLEMENT_CLASS (ADynamicLight)
IMPLEMENT_CLASS (AVavoomLight)
IMPLEMENT_CLASS (AVavoomLightWhite)
IMPLEMENT_CLASS (AVavoomLightColor)

void AVavoomLight::BeginPlay ()
{
	// This must not call Super::BeginPlay!
	ChangeStatNum(STAT_DLIGHT);
	if (Sector) z -= Sector->floorplane.ZatPoint(x, y);
	lighttype = PointLight;
}

void AVavoomLightWhite::BeginPlay ()
{
	m_intensity[0] = args[0] * 4;
	args[LIGHT_RED] = 128;
	args[LIGHT_GREEN] = 128;
	args[LIGHT_BLUE] = 128;

	Super::BeginPlay();
}

void AVavoomLightColor::BeginPlay ()
{
	int l_args[5];
	memcpy(l_args, args, sizeof(l_args));
	memset(args, 0, sizeof(args));
	m_intensity[0] = l_args[0] * 4;
	args[LIGHT_RED] = l_args[1] >> 1;
	args[LIGHT_GREEN] = l_args[2] >> 1;
	args[LIGHT_BLUE] = l_args[3] >> 1;

	Super::BeginPlay();
}

static FRandom randLight;

//==========================================================================
//
// Base class
//
//==========================================================================

//==========================================================================
//
//
//
//==========================================================================
void ADynamicLight::Serialize(FArchive &arc)
{
	Super::Serialize (arc);
	arc << lightflags << lighttype;
	arc << m_tickCount << m_currentIntensity;
	arc << m_intensity[0] << m_intensity[1];

	if (lighttype == PulseLight) arc << m_lastUpdate << m_cycler;
	if (arc.IsLoading()) LinkLight();

}


//==========================================================================
//
//
//
//==========================================================================
void ADynamicLight::BeginPlay()
{
	//Super::BeginPlay();
	ChangeStatNum(STAT_DLIGHT);

	m_intensity[0] = args[LIGHT_INTENSITY];
	m_intensity[1] = args[LIGHT_SECONDARY_INTENSITY];
}

//==========================================================================
//
//
//
//==========================================================================
void ADynamicLight::PostBeginPlay()
{
	Super::PostBeginPlay();
	
	if (!(SpawnFlags & MTF_DORMANT))
	{
		Activate (NULL);
	}

	subsector = R_PointInSubsector(x,y);
}


//==========================================================================
//
//
//
//==========================================================================
void ADynamicLight::Activate(AActor *activator)
{
	// [BB] The server never displays dynamic light, so just keep them deactivated.
	if ( NETWORK_GetState( ) == NETSTATE_SERVER )
	{
		flags2 |= MF2_DORMANT;
		return;
	}

	//Super::Activate(activator);
	flags2&=~MF2_DORMANT;	

	m_currentIntensity = float(m_intensity[0]);
	m_tickCount = 0;

	if (lighttype == PulseLight)
	{
		float pulseTime = ANGLE_TO_FLOAT(this->angle) / TICRATE;
		
		m_lastUpdate = level.maptime;
		m_cycler.SetParams(float(m_intensity[1]), float(m_intensity[0]), pulseTime);
		m_cycler.ShouldCycle(true);
		m_cycler.SetCycleType(CYCLE_Sin);
		m_currentIntensity = (BYTE)m_cycler.GetVal();
	}
}


//==========================================================================
//
//
//
//==========================================================================
void ADynamicLight::Deactivate(AActor *activator)
{
	//Super::Deactivate(activator);
	flags2|=MF2_DORMANT;	
}


//==========================================================================
//
//
//
//==========================================================================
void ADynamicLight::Tick()
{
	if (vid_renderer == 0)
	{
		return;
	}
	if (IsOwned())
	{
		if (!target || !target->state)
		{
			this->Destroy();
			return;
		}
		if (target->flags & MF_UNMORPHED) return;
	}

	// Don't bother if the light won't be shown
	if (!IsActive()) return;

	// I am doing this with a type field so that I can dynamically alter the type of light
	// without having to create or maintain multiple objects.
	switch(lighttype)
	{
	case PulseLight:
	{
		float diff = (level.maptime - m_lastUpdate) / (float)TICRATE;
		
		m_lastUpdate = level.maptime;
		m_cycler.Update(diff);
		m_currentIntensity = m_cycler.GetVal();
		break;
	}

	case FlickerLight:
	{
		BYTE rnd = randLight();
		float pct = ANGLE_TO_FLOAT(angle)/360.f;
		
		m_currentIntensity = float(m_intensity[rnd >= pct * 255]);
		break;
	}

	case RandomFlickerLight:
	{
		int flickerRange = m_intensity[1] - m_intensity[0];
		float amt = randLight() / 255.f;
		
		m_tickCount++;
		
		if (m_tickCount > ANGLE_TO_FLOAT(angle))
		{
			m_currentIntensity = float(m_intensity[0] + (amt * flickerRange));
			m_tickCount = 0;
		}
		break;
	}

#if 0
	// These need some more work elsewhere
	case ColorFlickerLight:
	{
		BYTE rnd = randLight();
		float pct = ANGLE_TO_FLOAT(angle)/360.f;
		
		m_currentIntensity = m_intensity[rnd >= pct * 255];
		break;
	}

	case RandomColorFlickerLight:
	{
		int flickerRange = m_intensity[1] - m_intensity[0];
		float amt = randLight() / 255.f;
		
		m_tickCount++;
		
		if (m_tickCount > ANGLE_TO_FLOAT(angle))
		{
			m_currentIntensity = m_intensity[0] + (amt * flickerRange);
			m_tickCount = 0;
		}
		break;
	}
#endif

	case SectorLight:
	{
		float intensity;
		float scale = args[LIGHT_SCALE] / 8.f;
		
		if (scale == 0.f) scale = 1.f;
		
		intensity = Sector->lightlevel * scale;
		intensity = clamp<float>(intensity, 0.f, 255.f);
		
		m_currentIntensity = intensity;
		break;
	}

	case PointLight:
		m_currentIntensity = float(m_intensity[0]);
		break;
	}

	UpdateLocation();
}




//==========================================================================
//
//
//
//==========================================================================
void ADynamicLight::UpdateLocation()
{
	fixed_t oldx=x;
	fixed_t oldy=y;
	fixed_t oldradius=radius;
	float intensity;

	if (IsActive())
	{
		subsector_t *start = nullptr;
		if (AActor *owner = target)
		{
			if (m_offX == 0 && m_offZ == 0)
			{
				PrevX = x = owner->x;
				PrevY = y = owner->y;
			}
			else
			{
				angle_t angle = owner->angle >> ANGLETOFINESHIFT;
				PrevX = x = owner->x + FixedMul(m_offX, finecosine[angle]) + FixedMul(m_offZ, finesine[angle]);
				PrevY = y = owner->y + FixedMul(m_offX, finesine[angle]) - FixedMul(m_offZ, finecosine[angle]);
			}
			PrevZ = z = owner->z + m_offY + owner->GetBobOffset();
			start = subsector = R_PointInSubsector(x, y);
			Sector = subsector->sector;
		}


		// The radius being used here is always the maximum possible with the
		// current settings. This avoids constant relinking of flickering lights

		if (lighttype == FlickerLight || lighttype == RandomFlickerLight) 
		{
			intensity = float(m_intensity[1]);
		}
		else
		{
			intensity = m_currentIntensity;
		}

		// [AK] Take care of gl_lights_size and ZADF_FORCE_VIDEO_DEFAULTS.
		OVERRIDE_LIGHTS_SIZE_IF_NECESSARY

		radius = FLOAT2FIXED(intensity * 2.0f * gl_lights_size);

		if (x!=oldx || y!=oldy || radius!=oldradius) 
		{
			// Reuse the lookup for these exact coordinates on this update only.
			LinkLight(start);
		}
	}
}


//==========================================================================
//
//
//
//==========================================================================
void ADynamicLight::SetOffset(fixed_t x, fixed_t y, fixed_t z)
{
	m_offX = x;
	m_offY = y;
	m_offZ = z;
	UpdateLocation();
}


//==========================================================================
//
// The target pointer in dynamic lights should never be substituted unless 
// notOld is NULL (which indicates that the object was destroyed by force.)
//
//==========================================================================
size_t ADynamicLight::PointerSubstitution (DObject *old, DObject *notOld)
{
	AActor *saved_target = target;
	size_t ret = Super::PointerSubstitution(old, notOld);
	if (notOld != NULL) target = saved_target;
	return ret;
}

// The render BSP's XY geometry and partner links are fixed after PrepareSegs
// except on maps with polyobjects. Keep the same fixed-point differences and
// projection divisions as the live path, including zero-length segments.
namespace
{
	struct LightSeg
	{
		fixed_t x, y, dx, dy;
		float fx, fy, fdx, fdy, length2;
		side_t *side;
		line_t *line;
		subsector_t *other;

		void Init(const seg_t &seg)
		{
			x = seg.v1->x;
			y = seg.v1->y;
			dx = fixed_t(unsigned(seg.v2->x) - unsigned(x));
			dy = fixed_t(unsigned(seg.v2->y) - unsigned(y));
			fx = FIXED2FLOAT(x);
			fy = FIXED2FLOAT(y);
			fdx = FIXED2FLOAT(dx);
			fdy = FIXED2FLOAT(dy);
			length2 = fdx * fdx + fdy * fdy;
			side = seg.sidedef;
			line = seg.linedef;
			other = seg.PartnerSeg ? seg.PartnerSeg->Subsector : nullptr;
		}

		float DistanceSquared(fixed_t lx, fixed_t ly) const
		{
			const fixed_t ox = fixed_t(unsigned(lx) - unsigned(x));
			const fixed_t oy = fixed_t(unsigned(ly) - unsigned(y));
			float u = (FIXED2FLOAT(ox) * fdx + FIXED2FLOAT(oy) * fdy) / length2;
			if (u < 0.f) u = 0.f;
			if (u > 1.f) u = 1.f;
			const float px = (fx + u * fdx) - FIXED2FLOAT(lx);
			const float py = (fy + u * fdy) - FIXED2FLOAT(ly);
			return px * px + py * py;
		}
	};

	std::unique_ptr<LightSeg[]> lightSegs;
	std::unique_ptr<FLightNode *[]> lightSlots;
}

void gl_ClearLightLinks()
{
	lightSegs.reset();
	lightSlots.reset();
}

void gl_PrepareLightLinks()
{
	gl_ClearLightLinks();
	const size_t targets = size_t(numsubsectors) + size_t(numsides);
	if (targets && targets <= (4u << 20) / sizeof(FLightNode *))
		lightSlots.reset(new (std::nothrow) FLightNode *[targets]());

	if (po_NumPolyobjs || numsegs <= 0 || size_t(numsegs) > (16u << 20) / sizeof(LightSeg)) return;
	std::unique_ptr<LightSeg[]> data(new (std::nothrow) LightSeg[numsegs]);
	if (!data) return;
	for (int i = 0; i < numsegs; ++i)
	{
		if (!segs[i].v1 || !segs[i].v2) return;
		data[i].Init(segs[i]);
	}
	lightSegs = std::move(data);
}

// Relinking runs synchronously on the owner. Slots are scratch space for one
// traversal, cleared as we sweep its links. Early loads and oversized levels
// retain the local hash with a full list search on probe overflow.
static FreeList<FLightNode> freelist;

struct ADynamicLight::LinkIndex
{
	FLightNode *slots[256];
	FLightNode **direct = lightSlots.get();

	LinkIndex()
	{
		if (!direct) memset(slots, 0, sizeof(slots));
	}

	FLightNode **DirectSlot(side_t *side) { return direct + numsubsectors + (side - sides); }
	FLightNode **DirectSlot(subsector_t *sub) { return direct + (sub - subsectors); }

	template<class T> FLightNode **Slot(T *target)
	{
		if (direct) return DirectSlot(target);
		const auto hash = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(target) >> 3) * 2654435761u;
		for (unsigned n = 0; n < 4; ++n)
		{
			auto &slot = slots[((hash >> 24) + n) & 255];
			if (!slot || slot->targ == target) return &slot;
		}
		return nullptr;
	}

	template<class T> void Mark(FLightNode *head)
	{
		for (auto *node = head; node; node = node->nextTarget)
		{
			node->lightsource = nullptr;
			if (auto **slot = Slot(static_cast<T *>(node->targ))) *slot = node;
		}
	}

	template<class T> void Add(FLightNode *&thread, T *target, ADynamicLight *light, FLightNode *&head)
	{
		auto **slot = Slot(target);
		auto *node = slot ? *slot : head;
		while (node && node->targ != target) node = node->nextTarget;
		if (node)
		{
			node->lightsource = light;
			return;
		}

		node = freelist.GetNew();
		node->targ = target;
		node->lightsource = light;
		node->prevTarget = &head;
		node->nextTarget = head;
		if (head) head->prevTarget = &node->nextTarget;
		head = node;

		node->prevLight = &thread;
		node->nextLight = thread;
		if (thread) thread->prevLight = &node->nextLight;
		thread = node;
		if (slot) *slot = node;
	}
};

//=============================================================================
//
// P_DelSecnode() deletes a sector node from the list of
// sectors this object appears in. Returns a pointer to the next node
// on the linked list, or NULL.
//
//=============================================================================

static FLightNode * DeleteLightNode(FLightNode * node)
{
	FLightNode * tn;  // next node on thing thread
	
	if (node)
    {
		
		*node->prevTarget = node->nextTarget;
		if (node->nextTarget) node->nextTarget->prevTarget=node->prevTarget;

		*node->prevLight = node->nextLight;
		if (node->nextLight) node->nextLight->prevLight=node->prevLight;
		
		// Return this node to the freelist
		tn=node->nextTarget;
		freelist.Release(node);
		return(tn);
    }
	return(NULL);
}                             // phares 3/13/98



//==========================================================================
//
// Gets the light's distance to a line
//
//==========================================================================

float ADynamicLight::DistToSeg(seg_t *seg)
{
	LightSeg live;
	live.Init(*seg);
	return live.DistanceSquared(x, y);
}


//==========================================================================
//
// Collect all touched sidedefs and subsectors
// to sidedefs and sector parts.
//
//==========================================================================

void ADynamicLight::CollectWithinRadius(subsector_t *subSec, float radius, LinkIndex &index)
{
	if (!subSec) return;

	bool additive = (flags4&MF4_ADDITIVE) || gl_lights_additive;

	subSec->validcount = ::validcount;

	index.Add(subSec->lighthead[additive], subSec, this, touching_subsectors);

	if (lightSegs && !po_NumPolyobjs && subSec->numlines)
	{
		const auto *first = lightSegs.get() + (subSec->firstline - segs);
		for (unsigned i = 0; i < subSec->numlines; ++i)
		{
			const auto &edge = first[i];
			if (edge.side && edge.line && edge.line->validcount != ::validcount &&
				DMulScale32(fixed_t(unsigned(y) - unsigned(edge.y)), edge.dx,
				            fixed_t(unsigned(edge.x) - unsigned(x)), edge.dy) <= 0)
			{
				edge.line->validcount = ::validcount;
				index.Add(edge.side->lighthead[additive], edge.side, this, touching_sides);
			}
			if (edge.other && edge.other->validcount != ::validcount && edge.DistanceSquared(x, y) <= radius)
				CollectWithinRadius(edge.other, radius, index);
		}
		return;
	}

	for (unsigned int i = 0; i < subSec->numlines; i++)
	{
		seg_t * seg = subSec->firstline + i;

		if (seg->sidedef && seg->linedef && seg->linedef->validcount!=::validcount)
		{
			// light is in front of the seg
			if (DMulScale32 (y-seg->v1->y, seg->v2->x-seg->v1->x, seg->v1->x-x, seg->v2->y-seg->v1->y) <=0)
			{
				seg->linedef->validcount=validcount;
				index.Add(seg->sidedef->lighthead[additive], seg->sidedef, this, touching_sides);
			}
		}

		seg_t *partner = seg->PartnerSeg;
		if (partner)
		{
			subsector_t *sub = partner->Subsector;
			if (sub != NULL && sub->validcount!=::validcount)
			{
				// check distance from x/y to seg and if within radius add opposing subsector (lather/rinse/repeat)
				if (DistToSeg(seg) <= radius)
				{
					CollectWithinRadius(sub, radius, index);
				}
			}
		}
	}
}

//==========================================================================
//
// Link the light into the world
//
//==========================================================================

void ADynamicLight::LinkLight(subsector_t *start)
{
	LinkIndex index;
	index.Mark<side_t>(touching_sides);
	index.Mark<subsector_t>(touching_subsectors);

	if (radius>0)
	{
		// passing in radius*radius allows us to do a distance check without any calls to sqrtf
		::validcount++;
		subsector_t *subSec = start ? start : R_PointInSubsector(x, y);
		if (subSec)
		{
			float fradius = FIXED2FLOAT(radius);
			CollectWithinRadius(subSec, fradius*fradius, index);
		}
	}
		
	// Delete old links that the traversal did not reclaim.
	FLightNode *node = touching_sides;
	while (node)
	{
		if (index.direct) *index.DirectSlot(static_cast<side_t *>(node->targ)) = nullptr;
		if (node->lightsource == NULL)
		{
			node = DeleteLightNode(node);
		}
		else
			node = node->nextTarget;
	}

	node = touching_subsectors;
	while (node)
	{
		if (index.direct) *index.DirectSlot(static_cast<subsector_t *>(node->targ)) = nullptr;
		if (node->lightsource == NULL)
		{
			node = DeleteLightNode(node);
		}
		else
			node = node->nextTarget;
	}
}


//==========================================================================
//
// Deletes the link lists
//
//==========================================================================
void ADynamicLight::UnlinkLight ()
{
	if (owned && target != NULL)
	{
		// Delete reference in owning actor
		for(int c=target->dynamiclights.Size()-1; c>=0; c--)
		{
			if (target->dynamiclights[c] == this)
			{
				target->dynamiclights.Delete(c);
				break;
			}
		}
	}
	while (touching_sides) touching_sides = DeleteLightNode(touching_sides);
	while (touching_subsectors) touching_subsectors = DeleteLightNode(touching_subsectors);
}

void ADynamicLight::Destroy()
{
	UnlinkLight();
	Super::Destroy();
}


//==========================================================================
//
// Needed for garbage collection
//
//==========================================================================

size_t AActor::PropagateMark()
{
	for (unsigned i=0; i<dynamiclights.Size(); i++)
	{
		GC::Mark(dynamiclights[i]);
	}
	return Super::PropagateMark();
}



CCMD(listlights)
{
	int walls, sectors;
	int allwalls=0, allsectors=0;
	int i=0;
	ADynamicLight * dl;
	TThinkerIterator<ADynamicLight> it;

	while ((dl=it.Next()))
	{
		walls=0;
		sectors=0;
		Printf("%s at (%f, %f, %f), color = 0x%02x%02x%02x, radius = %f ",
			dl->target? dl->target->GetClass()->TypeName.GetChars() : dl->GetClass()->TypeName.GetChars(),
			FIXED2FLOAT(dl->x), FIXED2FLOAT(dl->y), FIXED2FLOAT(dl->z), dl->args[LIGHT_RED], 
			dl->args[LIGHT_GREEN], dl->args[LIGHT_BLUE], FIXED2FLOAT(dl->radius));
		i++;

		if (dl->target)
		{
			FTextureID spr = gl_GetSpriteFrame(dl->target->sprite, dl->target->frame, 0, 0, NULL);
			Printf(", frame = %s ", TexMan[spr]->Name);
		}


		FLightNode * node;

		node=dl->touching_sides;

		while (node)
		{
			walls++;
			allwalls++;
			node = node->nextTarget;
		}

		node=dl->touching_subsectors;

		while (node)
		{
			allsectors++;
			sectors++;
			node = node->nextTarget;
		}

		Printf("- %d walls, %d subsectors\n", walls, sectors);

	}
	Printf("%i dynamic lights, %d walls, %d subsectors\n\n\n", i, allwalls, allsectors);
}

CCMD(listsublights)
{
	for(int i=0;i<numsubsectors;i++)
	{
		subsector_t *sub = &subsectors[i];
		int lights = 0;
		int addlights = 0;

		FLightNode * node = sub->lighthead[0];
		while (node != NULL)
		{
			lights++;
			node = node->nextLight;
		}

		node = sub->lighthead[1];
		while (node != NULL)
		{
			addlights++;
			node = node->nextLight;
		}
		Printf(PRINT_LOG, "Subsector %d - %d lights, %d additive lights\n", i, lights, addlights);
	}
}

