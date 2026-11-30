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

// r_beam.c -- beam rendering
// moved from r_main.c

#include "r_local.h"

#define NUM_BEAM_POINTS		16

/*
=======================
R_RenderBeam
=======================
*/
void R_RenderBeam (vec3_t segments[], int numSegments, float size, color_t color)
{
	float		len;
//	vec3_t		up		= {vup[0]    * 0.75f, vup[1]    * 0.75f, vup[2]    * 0.75f};
//	vec3_t		right	= {vright[0] * 0.75f, vright[1] * 0.75f, vright[2] * 0.75f};
	vec3_t		start, end;
	vec3_t		vert[4], dir, dir_norm, segDir, segDirNorm, ang_right, vdelta;
	vec3_t		points[NUM_BEAM_POINTS], start_verts[NUM_BEAM_POINTS], end_verts[NUM_BEAM_POINTS];
	vec3_t		perpVec;
	vec2_t		texCoord[4];
	vec4_t		beamColor;
	int			i, n;

	GL_TexEnv (GL_MODULATE);
	GL_DepthMask (false);
	GL_BlendFunc (GL_SRC_ALPHA, GL_ONE); // this fixes the black background
	GL_Enable (GL_BLEND);
	GL_ShadeModel (GL_SMOOTH);

	VectorCopy (segments[0], start);
	VectorCopy (segments[numSegments], end);
	Vector4Set (beamColor, (float)color[0]/255.0f, (float)color[1]/255.0f, (float)color[2]/255.0f, (float)color[3]/255.0f);

	if (r_beamstyle->integer)	// polygon beam
	{
		GL_Bind (glMedia.whiteTexture->texnum);

		VectorSubtract (end, start, dir);
		VectorCopy (dir, dir_norm);
		len = VectorNormalize(dir_norm);
		if (len == 0)
			return;

		PerpendicularVector (perpVec, dir_norm);
		VectorScale (perpVec, size / 2, perpVec);

		for (i = 0; i < NUM_BEAM_POINTS; i++) {
			RotatePointAroundVector (points[i], dir_norm, perpVec, (360.0f / NUM_BEAM_POINTS) * i);
		//	VectorAdd (points[i], start, start_verts[i]);
		//	VectorAdd (start_verts[i], dir, end_verts[i]);
		}

		rb_vertex = rb_index = 0;
		for (n = 0; n < numSegments; n++)
		{
			VectorSubtract (segments[n + 1], segments[n], segDir);
			VectorCopy (dir, segDirNorm);
			len = VectorNormalize(segDirNorm);
			if (len == 0)
				continue;

			c_alias_polys += 2 * NUM_BEAM_POINTS;

			for (i = 0; i < NUM_BEAM_POINTS; i++) {
				VectorAdd (points[i], segments[n], start_verts[i]);
				VectorAdd (start_verts[i], segDir, end_verts[i]);
			}

			for (i = 0; i < NUM_BEAM_POINTS; i++)
			{
				indexArray[rb_index++] = rb_vertex+0;
				indexArray[rb_index++] = rb_vertex+1;
				indexArray[rb_index++] = rb_vertex+2;
				indexArray[rb_index++] = rb_vertex+3;
				indexArray[rb_index++] = rb_vertex+2;
				indexArray[rb_index++] = rb_vertex+1;

				VA_SetElem2v (texCoordArray[0][rb_vertex], vec3_origin);
				VA_SetElem3v (vertexArray[rb_vertex], start_verts[i]);
				VA_SetElem4v (colorArray[rb_vertex], beamColor);
				rb_vertex++;

				VA_SetElem2v (texCoordArray[0][rb_vertex], vec3_origin);
				VA_SetElem3v (vertexArray[rb_vertex], end_verts[i]);
				VA_SetElem4v (colorArray[rb_vertex], beamColor);
				rb_vertex++;

				VA_SetElem2v (texCoordArray[0][rb_vertex], vec3_origin);
				VA_SetElem3v (vertexArray[rb_vertex], start_verts[(i+1) % NUM_BEAM_POINTS]);
				VA_SetElem4v (colorArray[rb_vertex], beamColor);
				rb_vertex++;

				VA_SetElem2v (texCoordArray[0][rb_vertex], vec3_origin);
				VA_SetElem3v (vertexArray[rb_vertex], end_verts[(i+1) % NUM_BEAM_POINTS]);
				VA_SetElem4v (colorArray[rb_vertex], beamColor);
				rb_vertex++;
			}
		}
	}
	else	// flat sprite beam
	{
		GL_Bind (glMedia.particleBeam->texnum);

		VectorSubtract (start, end, dir);
		VectorCopy (dir, dir_norm);
		len = VectorNormalize(dir_norm);
		if (len == 0)
			return;

		VectorSubtract (r_newrefdef.vieworg, start, vdelta);
		CrossProduct (dir_norm, vdelta, ang_right);
		if ( !VectorCompare(ang_right, vec3_origin) )
			VectorNormalize (ang_right);

		VectorScale (ang_right, size*2, ang_right);		// Knightmare- a little narrower, please

	/*	VectorAdd (start, ang_right, vert[0]);
		VectorAdd (end, ang_right, vert[1]);
		VectorSubtract (end, ang_right, vert[2]);
		VectorSubtract (start, ang_right, vert[3]); */

		Vector2Set (texCoord[0], 0, 1);
		Vector2Set (texCoord[1], 0, 0);
		Vector2Set (texCoord[2], 1, 0);
		Vector2Set (texCoord[3], 1, 1);

		rb_vertex = rb_index = 0;
		for (n = 0; n < numSegments; n++)
		{
			VectorSubtract (segments[n], segments[n + 1], segDir);
			len = VectorNormalize(segDir);
			if (len == 0)
				continue;

			c_alias_polys += 2;

			VectorAdd (segments[n], ang_right, vert[0]);
			VectorAdd (segments[n + 1], ang_right, vert[1]);
			VectorSubtract (segments[n + 1], ang_right, vert[2]);
			VectorSubtract (segments[n], ang_right, vert[3]);

			indexArray[rb_index++] = rb_vertex+0;
			indexArray[rb_index++] = rb_vertex+1;
			indexArray[rb_index++] = rb_vertex+2;
			indexArray[rb_index++] = rb_vertex+0;
			indexArray[rb_index++] = rb_vertex+2;
			indexArray[rb_index++] = rb_vertex+3;
			for (i = 0; i < 4; i++) {
				VA_SetElem2v (texCoordArray[0][rb_vertex], texCoord[i]);
				VA_SetElem3v (vertexArray[rb_vertex], vert[i]);
				VA_SetElem4v (colorArray[rb_vertex], beamColor);
				rb_vertex++;
			}
		}
	}

	RB_DrawArrays ();
	RB_DrawMeshTris ();

	GL_BlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	GL_TexEnv (GL_MODULATE);
	GL_DepthMask (true);
	GL_Disable (GL_BLEND);

	RB_DrawMeshTris ();
	rb_vertex = rb_index = 0;
}


/*
=======================
R_DrawLightningBeam
=======================
*/
#define MIN_LIGHTNING_SEGMENTS			3
#define MAX_LIGHTNING_SEGMENTS			7
#define MIN_LIGHTNING_SEGMENT_LENGTH	16
void R_DrawLightningBeam (vec3_t start, vec3_t end, float size, color_t color)
{
	vec3_t	dir, right, up, point;
	vec3_t	segments[MAX_LIGHTNING_SEGMENTS + 1];
	float	length, segmentLength, ofs;
	int		i, numSegments, maxSegments;

	VectorSubtract(end, start, dir);
	length = VectorNormalize (dir);

	maxSegments = min(max(length / MIN_LIGHTNING_SEGMENT_LENGTH, 1), MAX_LIGHTNING_SEGMENTS);
	if (maxSegments <= MIN_LIGHTNING_SEGMENTS)
		numSegments = maxSegments;
	else
		numSegments = MIN_LIGHTNING_SEGMENTS + Com_SlowRand() % (maxSegments - MIN_LIGHTNING_SEGMENTS + 1);

	if (numSegments > 1)
		MakeNormalVectors (dir, right, up);
	
	segmentLength = length / numSegments;
	for (i = 1; i < numSegments; i++) {
		VectorMA (start, i * segmentLength, dir, point);
		ofs = Com_SlowCrand() * (segmentLength * 0.35f);
		VectorMA (point, ofs, right, point);

		ofs = Com_SlowCrand() * (segmentLength * 0.35f);
		VectorMA (point, ofs, up, segments[i]);
	}

	VectorCopy (start, segments[0]);
	VectorCopy (end, segments[i]);

	R_RenderBeam (segments, numSegments, size, color);
}


/*
=======================
R_DrawBeam
=======================
*/
void R_DrawBeam (entity_t *e)
{
	color_t		color;
	vec3_t		segments[2];
	qboolean	fog_on = false;

	// disable fog on lasers
	if ( qglIsEnabled(GL_FOG) ) {	// check if fog is enabled
		fog_on = true;
		qglDisable (GL_FOG);		// if so, disable it
	}

	Vector4Set (color, ( d_8to24table[e->skinnum & 0xFF] ) & 0xFF,
						( d_8to24table[e->skinnum & 0xFF] >> 8 ) & 0xFF,
						( d_8to24table[e->skinnum & 0xFF] >> 16 ) & 0xFF,
						e->alpha * 255);

	// RF_GLOW specifies lightning-style beams
	if (e->flags & RF_GLOW) {
		R_DrawLightningBeam (e->origin, e->oldorigin, e->frame, color);
	}
	else {
		VectorCopy (e->origin, segments[0]);
		VectorCopy (e->oldorigin, segments[1]);
		R_RenderBeam (segments, 1, e->frame, color);
	}

	// re-enable fog if it was on
	if (fog_on) {
		qglEnable (GL_FOG);
	}
}