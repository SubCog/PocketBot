/*
===========================================================================
Copyright (C) 1997-2001 Id Software, Inc.

This file is part of Quake 2 source code.

Quake 2 source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake 2 source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake 2 source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

// cmodel_utils.c -- model utils

#include "qcommon.h"
#include "cmodel.h"

/*
===============================================================================

	EPAIR LOADING

===============================================================================
*/

#define MAX_EPAIRS_PER_ENTITY	64

/*
================
CM_GetValueForKeyname
================
*/
const char *CM_GetValueForKeyname (epair_t *inEpair, const char *keyName)
{
	int		i;

	if ( !inEpair || !keyName || (keyName[0] == 0) )
		return NULL;

	for (i = 0; inEpair[i].keyName != NULL; i++) {
		if ( !Q_stricmp(inEpair[i].keyName, (char *)keyName) )
			return inEpair[i].value;
	}

	return NULL;
}


/*
================
CM_GetEpairsForClassname
================
*/
int CM_GetEpairsForClassname (const char *entString, const char *className, epair_t **entEpairs)
{
	const char	*com_token = NULL, *classNameEpair = NULL;
	char		*p = NULL;
	char		keyName[MAX_TOKEN_CHARS], value[MAX_TOKEN_CHARS];
	epair_t		searchEpairs[MAX_EPAIRS_PER_ENTITY + 1] = {0};	// sized extra by 1 for NULL termination
	epair_t		*outEpairs = NULL;
	int			i, searchEpairCount = 0, numOutEpairs = 0;
	size_t		l;

	if ( !entString ) {
		Com_Error (ERR_DROP, "CM_GetEpairsForClassname: entString is NULL");
		*entEpairs = NULL;
		return 0;
	}
	if ( !className ) {
		Com_Error (ERR_DROP, "CM_GetEpairsForClassname: className is NULL");
		*entEpairs = NULL;
		return 0;
	}
	if (className[0] == 0) {
		Com_Error (ERR_DROP, "CM_GetEpairsForClassname: 0-length className");
		*entEpairs = NULL;
		return 0;
	}
	if ( !entEpairs ) {
		Com_Error (ERR_DROP, "CM_GetEpairsForClassname: entEpairs is NULL");
		*entEpairs = NULL;
		return 0;
	}

	p = (char *)entString;
	while (1)
	{
		com_token = COM_ParseExt (&p, true);

		// first character in an entity group must be opening brace
		if (com_token[0] != '{') {
			Com_Error (ERR_DROP, "CM_GetEpairsForClassname: expected '{', found '%s'", com_token);
			*entEpairs = NULL;
			return 0;
		}
		
		while (1)
		{
			// parse key
			com_token = COM_ParseExt (&p, true);
			if (com_token[0] == '}')	// done
				break;
			if ( !p ) {
				Com_Error (ERR_DROP, "CM_GetEpairsForClassname: EOF without closing brace");
				return 0;
			}
			Q_strncpyz (keyName, sizeof(keyName), com_token);

			// trim any trailing spaces
			l = strlen(keyName);
			while ( (l > 0) && (keyName[l-1] == ' ') ) {
				keyName[l-1] = '\0';
				l--;
			}

			// parse value	
			com_token = COM_ParseExt (&p, true);
			if ( !p ) {
				Com_Error (ERR_DROP, "CM_GetEpairsForClassname: EOF without closing brace");
				return 0;
			}
			if (com_token[0] == '}') {
				Com_Error (ERR_DROP, "CM_GetEpairsForClassname: closing brace without data");
				return 0;
			}
			if (searchEpairCount >= MAX_EPAIRS_PER_ENTITY) {
				Com_Error (ERR_DROP, "CM_GetEpairsForClassname: more than %i epairs found for %s\n", MAX_EPAIRS_PER_ENTITY, className);
				return 0;
			}
			Q_strncpyz (value, sizeof(value), com_token);

			// trim any trailing spaces
			l = strlen(value);
			while ( (l > 0) && (value[l-1] == ' ') ) {
				value[l-1] = '\0';
				l--;
			}

			// copy keyName and value to epairs array
			searchEpairs[searchEpairCount].keyName = CopyString (keyName);
			if ( !searchEpairs[searchEpairCount].keyName )
				continue;

			searchEpairs[searchEpairCount].value = CopyString (value);
			if ( !searchEpairs[searchEpairCount].value )
				continue;

			searchEpairCount++;
		}
		classNameEpair = CM_GetValueForKeyname(searchEpairs, "classname");

		// found it!
		if ( classNameEpair && !Q_stricmp((char *)classNameEpair, (char *)className) )
		{
			// allocate epairs array for return
			numOutEpairs = searchEpairCount;
			outEpairs = Z_Malloc((searchEpairCount + 1) * sizeof(epair_t));
			*entEpairs = outEpairs;

			// copy keyName and value pointers to dynamic array
			for (i = 0; i < searchEpairCount; i++) {
				outEpairs[i].keyName = searchEpairs[i].keyName;
				outEpairs[i].value = searchEpairs[i].value;
			}

			// null terminate dynamic array
			outEpairs[searchEpairCount].keyName = NULL;
			outEpairs[searchEpairCount].value = NULL;
			break;
		}
		else
		{	// free and clear searchEpairs
			for (i = 0; i < searchEpairCount; i++) {
				Z_Free (searchEpairs[i].keyName);
				Z_Free (searchEpairs[i].value);
				searchEpairs[i].keyName = searchEpairs[i].value = NULL;
				searchEpairCount = 0;
			}
			classNameEpair = NULL;
		}

		// check for end of entity string
		if ( !p )
			break;
	}

	return numOutEpairs;
}


/*
================
CM_FreeEpairs
================
*/
void CM_FreeEpairs (epair_t **entEpairs)
{
	epair_t		*inEpairs = NULL;
	int			i;

	if ( !entEpairs )
		return;

	inEpairs = *entEpairs;

	for (i = 0; inEpairs[i].keyName != NULL; i++) {
		Z_Free (inEpairs[i].keyName);
		Z_Free (inEpairs[i].value);
	}
	Z_Free (inEpairs);
	inEpairs = NULL;
}

/*
===============================================================================

BOX TRACING

===============================================================================
*/

// 1/32 epsilon to keep floating point happy
#define	DIST_EPSILON	(0.03125)

vec3_t	trace_start, trace_end;
vec3_t	trace_mins, trace_maxs;
vec3_t	trace_extents;

trace_t	trace_trace;
int		trace_contents;
qboolean	trace_ispoint;		// optimized case

/*
================
CM_ClipBoxToBrush
================
*/
void CM_ClipBoxToBrush (vec3_t mins, vec3_t maxs, vec3_t p1, vec3_t p2, trace_t *trace, cbrush_t *brush)
{
	int				i, j;
	cplane_t		*plane, *clipplane;
	float			dist;
	float			enterfrac, leavefrac;
	vec3_t			ofs;
	float			d1, d2;
	qboolean		getout, startout;
	float			f;
	cbrushside_t	*side, *leadside;

	enterfrac = -1;
	leavefrac = 1;
	clipplane = NULL;

	if ( !brush->numsides )
		return;

	c_brush_traces++;

	getout = false;
	startout = false;
	leadside = NULL;

	for (i = 0; i < brush->numsides; i++)
	{
		side = &map_brushsides[brush->firstbrushside+i];
		plane = side->plane;

		// FIXME: special case for axial

		if (!trace_ispoint)
		{	// general box case

			// push the plane out apropriately for mins/maxs

			// FIXME: use signbits into 8 way lookup for each mins/maxs
			for (j = 0; j < 3; j++)
			{
				if (plane->normal[j] < 0)
					ofs[j] = maxs[j];
				else
					ofs[j] = mins[j];
			}
			dist = DotProduct (ofs, plane->normal);
			dist = plane->dist - dist;
		}
		else
		{	// special point case
			dist = plane->dist;
		}

		d1 = DotProduct (p1, plane->normal) - dist;
		d2 = DotProduct (p2, plane->normal) - dist;

		if (d2 > 0)
			getout = true;	// endpoint is not in solid
		if (d1 > 0)
			startout = true;

		// if completely in front of face, no intersection
		if (d1 > 0 && d2 >= d1)
			return;

		if (d1 <= 0 && d2 <= 0)
			continue;

		// crosses face
		if (d1 > d2)
		{	// enter
			f = (d1-DIST_EPSILON) / (d1-d2);
			if (f > enterfrac)
			{
				enterfrac = f;
				clipplane = plane;
				leadside = side;
			}
		}
		else
		{	// leave
			f = (d1+DIST_EPSILON) / (d1-d2);
			if (f < leavefrac)
				leavefrac = f;
		}
	}

	if ( !startout )
	{	// original point was inside brush
		trace->startsolid = true;
		if ( !getout )
			trace->allsolid = true;
		return;
	}
	if (enterfrac < leavefrac)
	{
		if ( (enterfrac > -1) && (enterfrac < trace->fraction) )
		{
			if (enterfrac < 0)
				enterfrac = 0;
			trace->fraction = enterfrac;
			trace->plane = *clipplane;
			trace->surface = &(leadside->surface->c);
			trace->contents = brush->contents;
		}
	}
}


/*
================
CM_TestBoxInBrush
================
*/
void CM_TestBoxInBrush (vec3_t mins, vec3_t maxs, vec3_t p1,
					  trace_t *trace, cbrush_t *brush)
{
	int			i, j;
	cplane_t	*plane;
	float		dist;
	vec3_t		ofs;
	float		d1;
	cbrushside_t	*side;

	if (!brush->numsides)
		return;

	for (i = 0; i < brush->numsides; i++)
	{
		side = &map_brushsides[brush->firstbrushside+i];
		plane = side->plane;

		// FIXME: special case for axial

		// general box case

		// push the plane out apropriately for mins/maxs

		// FIXME: use signbits into 8 way lookup for each mins/maxs
		for (j = 0; j < 3; j++)
		{
			if (plane->normal[j] < 0)
				ofs[j] = maxs[j];
			else
				ofs[j] = mins[j];
		}
		dist = DotProduct (ofs, plane->normal);
		dist = plane->dist - dist;

		d1 = DotProduct (p1, plane->normal) - dist;

		// if completely in front of face, no intersection
		if (d1 > 0)
			return;

	}

	// inside this brush
	trace->startsolid = trace->allsolid = true;
	trace->fraction = 0;
	trace->contents = brush->contents;
}


/*
================
CM_TraceToLeaf
================
*/
void CM_TraceToLeaf (int leafnum)
{
	int			k;
	int			brushnum;
	cleaf_t		*leaf;
	cbrush_t	*b;

	leaf = &map_leafs[leafnum];
	if ( !(leaf->contents & trace_contents))
		return;
	// trace line against all brushes in the leaf
	for (k = 0; k < leaf->numleafbrushes; k++)
	{
		brushnum = map_leafbrushes[leaf->firstleafbrush+k];
		b = &map_brushes[brushnum];
		if (b->checkcount == checkcount)
			continue;	// already checked this brush in another leaf
		b->checkcount = checkcount;

		if ( !(b->contents & trace_contents))
			continue;
		CM_ClipBoxToBrush (trace_mins, trace_maxs, trace_start, trace_end, &trace_trace, b);
		if (!trace_trace.fraction)
			return;
	}

}


/*
================
CM_TestInLeaf
================
*/
void CM_TestInLeaf (int leafnum)
{
	int			k;
	int			brushnum;
	cleaf_t		*leaf;
	cbrush_t	*b;

	leaf = &map_leafs[leafnum];
	if ( !(leaf->contents & trace_contents))
		return;
	// trace line against all brushes in the leaf
	for (k = 0; k < leaf->numleafbrushes; k++)
	{
		brushnum = map_leafbrushes[leaf->firstleafbrush+k];
		b = &map_brushes[brushnum];
		if (b->checkcount == checkcount)
			continue;	// already checked this brush in another leaf
		b->checkcount = checkcount;

		if ( !(b->contents & trace_contents))
			continue;
		CM_TestBoxInBrush (trace_mins, trace_maxs, trace_start, &trace_trace, b);
		if (!trace_trace.fraction)
			return;
	}

}


/*
==================
CM_RecursiveHullCheck
==================
*/
void CM_RecursiveHullCheck (int num, float p1f, float p2f, vec3_t p1, vec3_t p2)
{
	cnode_t		*node;
	cplane_t	*plane;
	float		t1, t2, offset;
	float		frac, frac2;
	float		idist;
	int			i;
	vec3_t		mid;
	int			side;
	float		midf;

	if (trace_trace.fraction <= p1f)
		return;		// already hit something nearer

	// if < 0, we are in a leaf node
	if (num < 0)
	{
		CM_TraceToLeaf (-1-num);
		return;
	}

	//
	// find the point distances to the seperating plane
	// and the offset for the size of the box
	//
	node = map_nodes + num;
	plane = node->plane;

	if (plane->type < 3)
	{
		t1 = p1[plane->type] - plane->dist;
		t2 = p2[plane->type] - plane->dist;
		offset = trace_extents[plane->type];
	}
	else
	{
		t1 = DotProduct (plane->normal, p1) - plane->dist;
		t2 = DotProduct (plane->normal, p2) - plane->dist;
		if (trace_ispoint)
			offset = 0;
		else
			offset = fabs(trace_extents[0]*plane->normal[0]) +
				fabs(trace_extents[1]*plane->normal[1]) +
				fabs(trace_extents[2]*plane->normal[2]);
	}

#if 0
CM_RecursiveHullCheck (node->children[0], p1f, p2f, p1, p2);
CM_RecursiveHullCheck (node->children[1], p1f, p2f, p1, p2);
return;
#endif

	// see which sides we need to consider
	if (t1 >= offset && t2 >= offset)
	{
		CM_RecursiveHullCheck (node->children[0], p1f, p2f, p1, p2);
		return;
	}
	if (t1 < -offset && t2 < -offset)
	{
		CM_RecursiveHullCheck (node->children[1], p1f, p2f, p1, p2);
		return;
	}

	// put the crosspoint DIST_EPSILON pixels on the near side
	if (t1 < t2)
	{
		idist = 1.0/(t1-t2);
		side = 1;
		frac2 = (t1 + offset + DIST_EPSILON)*idist;
		frac = (t1 - offset + DIST_EPSILON)*idist;
	}
	else if (t1 > t2)
	{
		idist = 1.0/(t1-t2);
		side = 0;
		frac2 = (t1 - offset - DIST_EPSILON)*idist;
		frac = (t1 + offset + DIST_EPSILON)*idist;
	}
	else
	{
		side = 0;
		frac = 1;
		frac2 = 0;
	}

	// move up to the node
	if (frac < 0)
		frac = 0;
	if (frac > 1)
		frac = 1;
		
	midf = p1f + (p2f - p1f)*frac;
	for (i = 0; i < 3; i++)
		mid[i] = p1[i] + frac*(p2[i] - p1[i]);

	CM_RecursiveHullCheck (node->children[side], p1f, midf, p1, mid);


	// go past the node
	if (frac2 < 0)
		frac2 = 0;
	if (frac2 > 1)
		frac2 = 1;
		
	midf = p1f + (p2f - p1f)*frac2;
	for (i = 0; i < 3; i++)
		mid[i] = p1[i] + frac2*(p2[i] - p1[i]);

	CM_RecursiveHullCheck (node->children[side^1], midf, p2f, mid, p2);
}


//======================================================================

/*
==================
CM_BoxTrace
==================
*/
trace_t CM_BoxTrace (vec3_t start, vec3_t end, vec3_t mins, vec3_t maxs, int headnode, int brushmask)
{
	int		i;
#ifdef DK_BSP_SUPPORT
	int		dk_brushmask;
#endif	// DK_BSP_SUPPORT

	checkcount++;		// for multi-check avoidance

	c_traces++;			// for statistics, may be zeroed

	// fill in a default trace
	memset (&trace_trace, 0, sizeof(trace_trace));
	trace_trace.fraction = 1;
	trace_trace.surface = &(nullsurface.c);

	if (!numnodes)	// map not loaded
		return trace_trace;

	// remap brushmask for DK BSPs
#ifdef DK_BSP_SUPPORT
	if (map_uses_dk_flags->integer >= 1)
	{
		if (brushmask == MASK_SOLID)
			dk_brushmask = DK_MASK_SOLID;
		else if (brushmask == MASK_PLAYERSOLID)
			dk_brushmask = DK_MASK_PLAYERSOLID;
		else if (brushmask == MASK_DEADSOLID)
			dk_brushmask = DK_MASK_DEADSOLID;
		else if (brushmask == MASK_MONSTERSOLID)
			dk_brushmask = DK_MASK_MONSTERSOLID;
		else if (brushmask == MASK_SHOT)
			dk_brushmask = DK_MASK_SHOT;
		else
			dk_brushmask = brushmask;

		trace_contents = dk_brushmask;
	}
	else
#endif	// DK_BSP_SUPPORT
		trace_contents = brushmask;
	VectorCopy (start, trace_start);
	VectorCopy (end, trace_end);
	VectorCopy (mins, trace_mins); //crashes here
	VectorCopy (maxs, trace_maxs);

	//
	// check for position test special case
	//
	if ( (start[0] == end[0]) && (start[1] == end[1]) && (start[2] == end[2]) )
	{
		int		leafs[1024];
		int		i, numleafs;
		vec3_t	c1, c2;
		int		topnode;

		VectorAdd (start, mins, c1);
		VectorAdd (start, maxs, c2);
		for (i = 0; i < 3; i++)
		{
			c1[i] -= 1;
			c2[i] += 1;
		}

		numleafs = CM_BoxLeafnums_headnode (c1, c2, leafs, 1024, headnode, &topnode);
		for (i = 0; i < numleafs; i++)
		{
			CM_TestInLeaf (leafs[i]);
			if (trace_trace.allsolid)
				break;
		}
		VectorCopy (start, trace_trace.endpos);
		return trace_trace;
	}

	//
	// check for point special case
	//
	if ( (mins[0] == 0) && (mins[1] == 0) && (mins[2] == 0) &&
		(maxs[0] == 0) && (maxs[1] == 0) && (maxs[2] == 0) )
	{
		trace_ispoint = true;
		VectorClear (trace_extents);
	}
	else
	{
		trace_ispoint = false;
		trace_extents[0] = -mins[0] > maxs[0] ? -mins[0] : maxs[0];
		trace_extents[1] = -mins[1] > maxs[1] ? -mins[1] : maxs[1];
		trace_extents[2] = -mins[2] > maxs[2] ? -mins[2] : maxs[2];
	}

	//
	// general sweeping through world
	//
	CM_RecursiveHullCheck (headnode, 0, 1, start, end);

	if (trace_trace.fraction == 1)
	{
		VectorCopy (end, trace_trace.endpos);
	}
	else
	{
		for (i = 0; i < 3; i++)
			trace_trace.endpos[i] = start[i] + trace_trace.fraction * (end[i] - start[i]);
	}
	return trace_trace;
}


/*
==================
CM_TransformedBoxTrace

Handles offseting and rotation of the end points for moving and
rotating entities
==================
*/
//#ifdef _WIN32
#if defined (_MSC_VER) && (_MSC_VER <= 1200)
#pragma optimize( "", off )
#endif


trace_t CM_TransformedBoxTrace (vec3_t start, vec3_t end, vec3_t mins, vec3_t maxs, int headnode, int brushmask, vec3_t origin, vec3_t angles)
{
	trace_t		trace;
	vec3_t		start_l, end_l;
	vec3_t		a;
	vec3_t		forward, right, up;
	vec3_t		temp;
	qboolean	rotated;

	// subtract origin offset
	VectorSubtract (start, origin, start_l);
	VectorSubtract (end, origin, end_l);

	// rotate start and end into the models frame of reference
	if ( (headnode != box_headnode) && (angles[0] || angles[1] || angles[2]) )
		rotated = true;
	else
		rotated = false;

	if (rotated)
	{
		AngleVectors (angles, forward, right, up);

		VectorCopy (start_l, temp);
		start_l[0] = DotProduct (temp, forward);
		start_l[1] = -DotProduct (temp, right);
		start_l[2] = DotProduct (temp, up);

		VectorCopy (end_l, temp);
		end_l[0] = DotProduct (temp, forward);
		end_l[1] = -DotProduct (temp, right);
		end_l[2] = DotProduct (temp, up);
	}

	// sweep the box through the model
	trace = CM_BoxTrace (start_l, end_l, mins, maxs, headnode, brushmask);

	if (rotated && trace.fraction != 1.0)
	{
		// FIXME: figure out how to do this with existing angles
		VectorNegate (angles, a);
		AngleVectors (a, forward, right, up);

		VectorCopy (trace.plane.normal, temp);
		trace.plane.normal[0] = DotProduct (temp, forward);
		trace.plane.normal[1] = -DotProduct (temp, right);
		trace.plane.normal[2] = DotProduct (temp, up);
	}

	trace.endpos[0] = start[0] + trace.fraction * (end[0] - start[0]);
	trace.endpos[1] = start[1] + trace.fraction * (end[1] - start[1]);
	trace.endpos[2] = start[2] + trace.fraction * (end[2] - start[2]);

	return trace;
}

//#ifdef _WIN32
#if defined (_MSC_VER) && (_MSC_VER <= 1200)
#pragma optimize( "", on )
#endif

/*
===============================================================================

PVS / PHS

===============================================================================
*/

/*
===================
CM_DecompressVis
===================
*/
void CM_DecompressVis (byte *in, byte *out)
{
	int		c;
	byte	*out_p;
	int		row;

	row = (numclusters+7)>>3;	
	out_p = out;

	if (!in || !numvisibility)
	{	// no vis info, so make all visible
		while (row)
		{
			*out_p++ = 0xff;
			row--;
		}
		return;		
	}

	do
	{
		if (*in)
		{
			*out_p++ = *in++;
			continue;
		}
	
		c = in[1];
		in += 2;
		if ((out_p - out) + c > row)
		{
			c = row - (out_p - out);
			Com_DPrintf (S_COLOR_YELLOW"Warning: Vis decompression overrun\n");
		}
		while (c)
		{
			*out_p++ = 0;
			c--;
		}
	} while (out_p - out < row);
}


byte	pvsrow[MAX_MAP_LEAFS/8];
byte	phsrow[MAX_MAP_LEAFS/8];

/*
===================
CM_ClusterPVS
===================
*/
byte	*CM_ClusterPVS (int cluster)
{
	if (cluster == -1)
		memset (pvsrow, 0, (numclusters+7)>>3);
	else
		CM_DecompressVis (map_visibility + map_vis->bitofs[cluster][DVIS_PVS], pvsrow);
	return pvsrow;
}


/*
===================
CM_ClusterPHS
===================
*/
byte	*CM_ClusterPHS (int cluster)
{
	if (cluster == -1)
		memset (phsrow, 0, (numclusters+7)>>3);
	else
		CM_DecompressVis (map_visibility + map_vis->bitofs[cluster][DVIS_PHS], phsrow);
	return phsrow;
}

/*
===============================================================================

AREAPORTALS

===============================================================================
*/

/*
====================
FloodArea_r
====================
*/
void FloodArea_r (carea_t *area, int floodnum)
{
	int		i;
	dareaportal_t	*p;

	if (area->floodvalid == floodvalid)
	{
		if (area->floodnum == floodnum)
			return;
		Com_Error (ERR_DROP, "FloodArea_r: reflooded");
	}

	area->floodnum = floodnum;
	area->floodvalid = floodvalid;
	p = &map_areaportals[area->firstareaportal];
	for (i = 0; i < area->numareaportals; i++, p++)
	{
		if (portalopen[p->portalnum])
			FloodArea_r (&map_areas[p->otherarea], floodnum);
	}
}


/*
====================
FloodAreaConnections
====================
*/
void	FloodAreaConnections (void)
{
	int		i;
	carea_t	*area;
	int		floodnum;

	// all current floods are now invalid
	floodvalid++;
	floodnum = 0;

	// area 0 is not used
	for (i = 1; i < numareas; i++)
	{
		area = &map_areas[i];
		if (area->floodvalid == floodvalid)
			continue;		// already flooded into
		floodnum++;
		FloodArea_r (area, floodnum);
	}

}


/*
====================
CM_SetAreaPortalState
====================
*/
void CM_SetAreaPortalState (int portalnum, qboolean open)
{
	if (portalnum > numareaportals)
		Com_Error (ERR_DROP, "areaportal > numareaportals");

	portalopen[portalnum] = open;
	FloodAreaConnections ();
}


/*
====================
CM_AreasConnected
====================
*/
qboolean CM_AreasConnected (int area1, int area2)
{
//	if (map_noareas->value)
	if (map_noareas->integer)
		return true;

	if (area1 > numareas || area2 > numareas)
		Com_Error (ERR_DROP, "area > numareas");

	if (map_areas[area1].floodnum == map_areas[area2].floodnum)
		return true;
	return false;
}


/*
=================
CM_WriteAreaBits

Writes a length byte followed by a bit vector of all the areas
that area in the same flood as the area parameter

This is used by the client refreshes to cull visibility
=================
*/
int CM_WriteAreaBits (byte *buffer, int area)
{
	int		i;
	int		floodnum;
	int		bytes;

	bytes = (numareas+7)>>3;

//	if (map_noareas->value)
	if (map_noareas->integer)
	{	// for debugging, send everything
		memset (buffer, 255, bytes);
	}
	else
	{
		memset (buffer, 0, bytes);

		floodnum = map_areas[area].floodnum;
		for (i = 0; i < numareas; i++)
		{
			if (map_areas[i].floodnum == floodnum || !area)
				buffer[i>>3] |= 1<<(i&7);
		}
	}

	return bytes;
}


/*
===================
CM_WritePortalState

Writes the portal state to a savegame file
===================
*/
#ifdef COMPRESSED_SAVEGAMES
void	CM_WritePortalState (fileHandle_t f)
{
	FS_Write (portalopen, sizeof(portalopen), f);
}
#else // COMPRESSED_SAVEGAMES
void	CM_WritePortalState (FILE *f)
{
	fwrite (portalopen, sizeof(portalopen), 1, f);
}
#endif // COMPRESSED_SAVEGAMES


/*
===================
CM_ReadPortalState

Reads the portal state from a savegame file
and recalculates the area connections
===================
*/
void	CM_ReadPortalState (fileHandle_t f)
{
	FS_Read (portalopen, sizeof(portalopen), f);
	FloodAreaConnections ();
}


/*
=============
CM_HeadnodeVisible

Returns true if any leaf under headnode has a cluster that
is potentially visible
=============
*/
qboolean CM_HeadnodeVisible (int nodenum, byte *visbits)
{
	int		leafnum;
	int		cluster;
	cnode_t	*node;

	if (nodenum < 0)
	{
		leafnum = -1-nodenum;
		cluster = map_leafs[leafnum].cluster;
		if (cluster == -1)
			return false;
		if (visbits[cluster>>3] & (1<<(cluster&7)))
			return true;
		return false;
	}

	node = &map_nodes[nodenum];
	if (CM_HeadnodeVisible(node->children[0], visbits))
		return true;
	return CM_HeadnodeVisible(node->children[1], visbits);
}
