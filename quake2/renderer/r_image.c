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

// r_image.c

#include "r_local.h"

#ifdef _WIN32 // Let's not use GLU on Linux/macOS -flibit
#define USE_GLU_MIPMAP
#endif	// _WIN32

image_t		gltextures[MAX_GLTEXTURES];
int			numgltextures;
int			base_textureid;		// gltextures[i] = base_textureid+i

static byte			 intensitytable[256];
static unsigned char gammatable[256];

cvar_t		*r_intensity;

unsigned int	d_8to24table[256];			// palette loaded from colormap.pcx
unsigned int	d_quakePalette[256];		// palette for MDL models
const byte		default_quakePal[768] = {	// default internal palette for MDL models
#include "../qcommon/q1palette.h"
};
unsigned int	d_DKSkinPalette[256];		// palette for Daikatana .wal skins
unsigned int	d_DKLevelPalette[256];		// palette for Daikatana .wal textures
char			d_DKLevelPalettePath[MAX_QPATH];	// palette dir for Daikatana .wal textures

qboolean GL_Upload8 (byte *data, int width, int height, imagetype_t type, unsigned int *palette);
qboolean GL_Upload32 (unsigned int *data, int width, int height, imagetype_t type);
void Draw_GetDKPalette (const char *name, dk_miptex_t *dk_mt, unsigned int *dest_palette);

int		gl_filter_min;
int		gl_filter_max;

typedef struct
{
	char *name;
	int	minimize, maximize;
} glmode_t;

glmode_t gl_modes[] = {
	{"GL_NEAREST", GL_NEAREST, GL_NEAREST},
	{"GL_LINEAR", GL_LINEAR, GL_LINEAR},
	{"GL_NEAREST_MIPMAP_NEAREST", GL_NEAREST_MIPMAP_NEAREST, GL_NEAREST},
	{"GL_LINEAR_MIPMAP_NEAREST", GL_LINEAR_MIPMAP_NEAREST, GL_LINEAR},
	{"GL_NEAREST_MIPMAP_LINEAR", GL_NEAREST_MIPMAP_LINEAR, GL_NEAREST},
	{"GL_LINEAR_MIPMAP_LINEAR", GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR}
};

#define NUM_GL_MODES (sizeof(gl_modes) / sizeof (glmode_t))


/*
===============
GL_UpdateAnisoMode
===============
*/
void GL_UpdateAnisoMode (void)
{
	int		i;
	image_t	*glt;

	// clamp selected anisotropy
	if (glConfig.anisotropic)
	{
		if (r_anisotropic->value > glConfig.max_anisotropy)
			Cvar_SetValue("r_anisotropic", glConfig.max_anisotropy);
		else if (r_anisotropic->value < 1.0)
			Cvar_SetValue("r_anisotropic", 1.0);
	}

	// change all the existing mipmap texture objects
	for (i = 0, glt = gltextures; i < numgltextures; i++, glt++)
	{
		if ( (glt->type != it_pic) && (glt->type != it_font) && (glt->type != it_scrap) && (glt->type != it_sky) )
		{
			GL_Bind (glt->texnum);
			// Set anisotropic filter if supported and enabled
			if (glConfig.anisotropic && r_anisotropic->value) {
				qglTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, r_anisotropic->value);
			}
		}
	}
}


/*
===============
GL_TextureMode
===============
*/
void GL_TextureMode (char *string)
{
	int		i;
	image_t	*glt;

	for (i = 0; i < NUM_GL_MODES; i++)
	{
		if ( !Q_stricmp(gl_modes[i].name, string) )
			break;
	}

	if (i == NUM_GL_MODES)
	{
		VID_Printf (PRINT_ALL, "bad filter name\n");
		return;
	}

	gl_filter_min = gl_modes[i].minimize;
	gl_filter_max = gl_modes[i].maximize;

	// clamp selected anisotropy
	if (glConfig.anisotropic)
	{
		if (r_anisotropic->value > glConfig.max_anisotropy)
			Cvar_SetValue("r_anisotropic", glConfig.max_anisotropy);
		else if (r_anisotropic->value < 1.0)
			Cvar_SetValue("r_anisotropic", 1.0);
	}

	// change all the existing mipmap texture objects
	for (i = 0, glt = gltextures; i < numgltextures; i++, glt++)
	{
		if ( (glt->type != it_pic) && (glt->type != it_font) && (glt->type != it_scrap) && (glt->type != it_sky) )
		{
			GL_Bind (glt->texnum);
			qglTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, gl_filter_min);
			qglTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, gl_filter_max);

			// Set anisotropic filter if supported and enabled
			if (glConfig.anisotropic && r_anisotropic->value) {
				qglTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, r_anisotropic->value);
			}
		}
	}
}

#if 0	// removed
/*
===============
GL_TextureAlphaMode
===============
*/
void GL_TextureAlphaMode (char *string)
{
	int		i;

	for (i = 0; i < NUM_GL_ALPHA_MODES; i++)
	{
		if ( !Q_stricmp( gl_alpha_modes[i].name, string ) )
			break;
	}

	if (i == NUM_GL_ALPHA_MODES)
	{
		VID_Printf (PRINT_ALL, "bad alpha texture mode name\n");
		return;
	}

	gl_tex_alpha_format = gl_alpha_modes[i].mode;
}

/*
===============
GL_TextureSolidMode
===============
*/
void GL_TextureSolidMode (char *string)
{
	int		i;

	for (i = 0; i < NUM_GL_SOLID_MODES; i++)
	{
		if ( !Q_stricmp( gl_solid_modes[i].name, string ) )
			break;
	}

	if (i == NUM_GL_SOLID_MODES)
	{
		VID_Printf (PRINT_ALL, "bad solid texture mode name\n");
		return;
	}

	gl_tex_solid_format = gl_solid_modes[i].mode;
}
#endif

/*
===============
R_ImageList_f
===============
*/
void R_ImageList_f (void)
{
	int		i;
	image_t	*image;
	int		texels;
	const char *palstrings[2] =
	{
		"RGB",
		"PAL"
	};

	VID_Printf (PRINT_ALL, "------------------\n");
	texels = 0;

	for (i = 0, image = gltextures; i < numgltextures; i++, image++)
	{
		if (image->texnum <= 0)
			continue;
		texels += image->upload_width*image->upload_height;
		switch (image->type)
		{
		case it_skin:
			VID_Printf (PRINT_ALL, "SKN");
			break;
		case it_sprite:
			VID_Printf (PRINT_ALL, "SPR");
			break;
		case it_wall:
			VID_Printf (PRINT_ALL, "WAL");
			break;
		case it_glowmap:
			VID_Printf (PRINT_ALL, "GLM");
			break;
		case it_pic:
			VID_Printf (PRINT_ALL, "PIC");
			break;
		case it_font:
			VID_Printf (PRINT_ALL, "FNT");
			break;
		case it_scrap:
			VID_Printf (PRINT_ALL, "SCR");
			break;
		case it_sky:
			VID_Printf (PRINT_ALL, "SKY");
			break;
		case it_classic_sky:
			VID_Printf (PRINT_ALL, "CSK");
			break;
		case it_part:
			VID_Printf (PRINT_ALL, "PRT");
			break;
		default:
			VID_Printf (PRINT_ALL, "   ");
			break;
		}

		VID_Printf (PRINT_ALL,  " %3i %3i %s: %s\n",
			image->upload_width, image->upload_height, palstrings[image->paletted], image->name);
	}
	VID_Printf (PRINT_ALL, "Total texel count (not counting mipmaps): %i\n", texels);
}


/*
=============================================================================

  scrap allocation

  Allocate all the little status bar obejcts into a single texture
  to crutch up inefficient hardware / drivers

=============================================================================
*/

//#define	MAX_SCRAPS		1	// moved to r_local.h
#define	SCRAP_BLOCK_WIDTH	256
#define	SCRAP_BLOCK_HEIGHT	256

int				scrap_allocated[MAX_SCRAPS][SCRAP_BLOCK_WIDTH];
byte			scrap_texels[MAX_SCRAPS][SCRAP_BLOCK_WIDTH*SCRAP_BLOCK_HEIGHT];
//qboolean		scrap_dirty;
qboolean		scrap_dirty[MAX_SCRAPS];
qboolean		scrap_check_dirty;

// returns a texture number and the position inside it
int Scrap_AllocBlock (int w, int h, int *x, int *y)
{
	int		i, j;
	int		best, best2;
	int		texnum;

	for (texnum=0; texnum<MAX_SCRAPS; texnum++)
	{
		best = SCRAP_BLOCK_HEIGHT;

		for (i = 0; i < SCRAP_BLOCK_WIDTH-w; i++)
		{
			best2 = 0;

			for (j = 0; j < w; j++)
			{
				if (scrap_allocated[texnum][i+j] >= best)
					break;
				if (scrap_allocated[texnum][i+j] > best2)
					best2 = scrap_allocated[texnum][i+j];
			}
			if (j == w)
			{	// this is a valid spot
				*x = i;
				*y = best = best2;
			}
		}

		if (best + h > SCRAP_BLOCK_HEIGHT)
			continue;

		for (i = 0; i < w; i++)
			scrap_allocated[texnum][*x + i] = best + h;

		return texnum;
	}

	return -1;
//	Sys_Error ("Scrap_AllocBlock: full");
}

int	scrap_uploads;

void Scrap_Upload (void)
{
/*	scrap_uploads++;
	GL_Bind (TEXNUM_SCRAPS);
	GL_Upload8 (scrap_texels[0], SCRAP_BLOCK_WIDTH, SCRAP_BLOCK_HEIGHT, it_scrap, d_8to24table);	// was it_pic
	scrap_dirty = false;
*/
	int		i;

	// Use array of scraps
	for (i = 0; i < MAX_SCRAPS; i++)
	{
		if (scrap_dirty[i]) {
			scrap_uploads++;
			GL_Bind (TEXNUM_SCRAPS + i);
			GL_Upload8 (scrap_texels[i], SCRAP_BLOCK_WIDTH, SCRAP_BLOCK_HEIGHT, it_scrap, d_8to24table);	// was it_pic
			scrap_dirty[i] = false;
		}
	}
	scrap_check_dirty = false;
}

/*
====================================================================

IMAGE FLOOD FILLING

====================================================================
*/

/*
=================
R_FloodFillSkin

Fill background pixels so mipmapping doesn't have haloes
=================
*/

typedef struct
{
	short		x, y;
} floodfill_t;

// must be a power of 2
#define FLOODFILL_FIFO_SIZE 0x1000
#define FLOODFILL_FIFO_MASK (FLOODFILL_FIFO_SIZE - 1)

#define FLOODFILL_STEP( off, dx, dy ) \
{ \
	if (pos[off] == fillcolor) \
	{ \
		pos[off] = 255; \
		fifo[inpt].x = x + (dx), fifo[inpt].y = y + (dy); \
		inpt = (inpt + 1) & FLOODFILL_FIFO_MASK; \
	} \
	else if (pos[off] != 255) fdc = pos[off]; \
}

void R_FloodFillSkin (byte *skin, int skinwidth, int skinheight, unsigned int *palette)
{
	byte				fillcolor = *skin;		// assume this is the pixel to fill
	floodfill_t			fifo[FLOODFILL_FIFO_SIZE];
	int					inpt = 0, outpt = 0;
	int					filledcolor = -1;
	int					i;

	// Knightmare- catch bad pointers
	if ( !skin || !palette )
		return;

	if (filledcolor == -1)
	{
		filledcolor = 0;
		// attempt to find opaque black
		for (i = 0; i < 256; ++i)
		{
		//	if (d_8to24table[i] == (255 << 0)) { // alpha 1.0
			// Knightmare- Quake palette support
			if (palette[i] == (255 << 0)) { // alpha 1.0
				filledcolor = i;
				break;
			}
		}
	}

	// can't fill to filled color or to transparent color (used as visited marker)
	if ( (fillcolor == filledcolor) || (fillcolor == 255) )
	{
	//	VID_Printf (PRINT_ALL, "not filling skin from %d to %d\n", fillcolor, filledcolor);
		return;
	}

	fifo[inpt].x = 0, fifo[inpt].y = 0;
	inpt = (inpt + 1) & FLOODFILL_FIFO_MASK;

	while (outpt != inpt)
	{
		int			x = fifo[outpt].x, y = fifo[outpt].y;
		int			fdc = filledcolor;
		byte		*pos = &skin[x + skinwidth * y];

		outpt = (outpt + 1) & FLOODFILL_FIFO_MASK;

		if (x > 0)				FLOODFILL_STEP( -1, -1, 0 );
		if (x < skinwidth - 1)	FLOODFILL_STEP( 1, 1, 0 );
		if (y > 0)				FLOODFILL_STEP( -skinwidth, 0, -1 );
		if (y < skinheight - 1)	FLOODFILL_STEP( skinwidth, 0, 1 );
		skin[x + skinwidth * y] = fdc;
	}
}

//=======================================================

/*
================
GL_ResampleTextureLerpLine
from DarkPlaces
================
*/

void GL_ResampleTextureLerpLine (byte *in, byte *out, int inwidth, int outwidth) 
{ 
	int j, xi, oldx = 0, f, fstep, l1, l2, endx;

	fstep = (int) (inwidth*65536.0f/outwidth); 
	endx = (inwidth-1); 
	for (j = 0,f = 0;j < outwidth;j++, f += fstep) 
	{ 
		xi = (int) f >> 16; 
		if (xi != oldx) 
		{ 
			in += (xi - oldx) * 4; 
			oldx = xi; 
		} 
		if (xi < endx) 
		{ 
			l2 = f & 0xFFFF; 
			l1 = 0x10000 - l2; 
			*out++ = (byte) ((in[0] * l1 + in[4] * l2) >> 16);
			*out++ = (byte) ((in[1] * l1 + in[5] * l2) >> 16); 
			*out++ = (byte) ((in[2] * l1 + in[6] * l2) >> 16); 
			*out++ = (byte) ((in[3] * l1 + in[7] * l2) >> 16); 
		} 
		else // last pixel of the line has no pixel to lerp to 
		{ 
			*out++ = in[0]; 
			*out++ = in[1]; 
			*out++ = in[2]; 
			*out++ = in[3]; 
		} 
	} 
}

/*
================
GL_ResampleTexture
================
*/
void GL_ResampleTexture (void *indata, int inwidth, int inheight, void *outdata, int outwidth, int outheight) 
{ 
	int i, j, yi, oldy, f, fstep, l1, l2, endy = (inheight-1);
	
	byte *inrow, *out, *row1, *row2; 
	out = outdata; 
	fstep = (int) (inheight*65536.0f/outheight); 

	row1 = malloc(outwidth*4); 
	row2 = malloc(outwidth*4); 
	inrow = indata; 
	oldy = 0; 
	GL_ResampleTextureLerpLine (inrow, row1, inwidth, outwidth); 
	GL_ResampleTextureLerpLine (inrow + inwidth*4, row2, inwidth, outwidth); 
	for (i = 0, f = 0;i < outheight;i++,f += fstep) 
	{ 
		yi = f >> 16; 
		if (yi != oldy) 
		{ 
			inrow = (byte *)indata + inwidth*4*yi; 
			if (yi == oldy+1) 
				memcpy(row1, row2, outwidth*4); 
			else 
				GL_ResampleTextureLerpLine (inrow, row1, inwidth, outwidth);

			if (yi < endy) 
				GL_ResampleTextureLerpLine (inrow + inwidth*4, row2, inwidth, outwidth); 
			else 
				memcpy(row2, row1, outwidth*4); 
			oldy = yi; 
		} 
		if (yi < endy) 
		{ 
			l2 = f & 0xFFFF; 
			l1 = 0x10000 - l2; 
			for (j = 0;j < outwidth;j++) 
			{ 
				*out++ = (byte) ((*row1++ * l1 + *row2++ * l2) >> 16); 
				*out++ = (byte) ((*row1++ * l1 + *row2++ * l2) >> 16); 
				*out++ = (byte) ((*row1++ * l1 + *row2++ * l2) >> 16); 
				*out++ = (byte) ((*row1++ * l1 + *row2++ * l2) >> 16); 
			} 
			row1 -= outwidth*4; 
			row2 -= outwidth*4; 
		} 
		else // last line has no pixels to lerp to 
		{ 
			for (j = 0;j < outwidth;j++) 
			{ 
				*out++ = *row1++; 
				*out++ = *row1++; 
				*out++ = *row1++; 
				*out++ = *row1++; 
			} 
			row1 -= outwidth*4; 
		} 
	} 
	free (row1); 
	free (row2); 
} 
/*
void GL_ResampleTexture (unsigned int *in, int inwidth, int inheight, unsigned int *out, int outwidth, int outheight)
{
	int				i, j;
	unsigned int	*inrow, *inrow2;
	unsigned int	frac, fracstep;
	unsigned int	p1[1024], p2[1024];
	byte			*pix1, *pix2, *pix3, *pix4;

	fracstep = inwidth*0x10000/outwidth;

	frac = fracstep>>2;
	for (i = 0; i < outwidth; i++)
	{
		p1[i] = 4*(frac>>16);
		frac += fracstep;
	}
	frac = 3*(fracstep>>2);
	for (i = 0; i < outwidth; i++)
	{
		p2[i] = 4*(frac>>16);
		frac += fracstep;
	}

	for (i = 0; i < outheight; i++, out += outwidth)
	{
		inrow = in + inwidth*(int)((i+0.25)*inheight/outheight);
		inrow2 = in + inwidth*(int)((i+0.75)*inheight/outheight);
		frac = fracstep >> 1;
		for (j = 0; j < outwidth; j++)
		{
			pix1 = (byte *)inrow + p1[j];
			pix2 = (byte *)inrow + p2[j];
			pix3 = (byte *)inrow2 + p1[j];
			pix4 = (byte *)inrow2 + p2[j];
			((byte *)(out+j))[0] = (pix1[0] + pix2[0] + pix3[0] + pix4[0])>>2;
			((byte *)(out+j))[1] = (pix1[1] + pix2[1] + pix3[1] + pix4[1])>>2;
			((byte *)(out+j))[2] = (pix1[2] + pix2[2] + pix3[2] + pix4[2])>>2;
			((byte *)(out+j))[3] = (pix1[3] + pix2[3] + pix3[3] + pix4[3])>>2;
		}
	}
}*/


#define MAX_UPSAMPLE_FACTOR	6	// limit to 6 (64x scaling)
/*
================
GL_UpscaleTexture
================
*/
void GL_UpscaleTexture (void *indata, int inwidth, int inheight, void *outdata, int scaleFactor, qboolean blend)
{
	if ( !indata || !outdata || (scaleFactor < 1) || (scaleFactor > MAX_UPSAMPLE_FACTOR) )
		return;

//	if ( (r_font_upscale->integer >= 2) && (scaleFactor == 1) ) {
	if ( blend && (scaleFactor == 1) ) {
		R_Upscale2x_Render (outdata, indata, inwidth, inheight);
	}
//	else if ( (r_font_upscale->integer >= 2) && (scaleFactor == 2) ) {
	else if ( blend && (scaleFactor == 2) ) {
		R_Upscale4x_Render (outdata, indata, inwidth, inheight);
	}
	else // if (scaleFactor >= 3)	// just block-copy each pixel
	{
		int				sizeMult = (1 << scaleFactor);
		int				x, y, i, j;
		unsigned int	*inL, *inP, *outL, *outP;

		for (y = 0; y < inheight; y++)
		{
			inL = (unsigned int *)indata + (y * inwidth);
			outL = (unsigned int *)outdata + (y * inwidth * sizeMult * sizeMult);

			for (x = 0; x < inwidth; x++)
			{
				inP = inL + x;
				outP = outL + (x * sizeMult);
				// copy each input pixel to sizeMult^2 pixels
				for (i = 0; i < sizeMult; i++)
				{
					for (j = 0; j < sizeMult; j++)
					{
						*(outP + (i * inwidth * sizeMult) + j) = *inP;
					}
				}
			}
		}
	}
}


/*
================
GL_LightScaleTexture

Scale up the pixel values in a texture to increase the
lighting range
================
*/
void GL_LightScaleTexture (unsigned int *in, int inwidth, int inheight, qboolean only_gamma )
{
	if ( only_gamma )
	{
		int		i, c;
		byte	*p;

		p = (byte *)in;

		c = inwidth*inheight;
		for (i = 0; i < c; i++, p+=4)
		{
			p[0] = gammatable[p[0]];
			p[1] = gammatable[p[1]];
			p[2] = gammatable[p[2]];
		}
	}
	else
	{
		int		i, c;
		byte	*p;

		p = (byte *)in;

		c = inwidth*inheight;
		for (i = 0; i < c; i++, p+=4)
		{
			p[0] = gammatable[intensitytable[p[0]]];
			p[1] = gammatable[intensitytable[p[1]]];
			p[2] = gammatable[intensitytable[p[2]]];
		}
	}
}

/*
================
GL_MipMap

Operates in place, quartering the size of the texture
================
*/
void GL_MipMap (byte *in, int width, int height)
{
	int		i, j;
	byte	*out;

	width <<=2;
	height >>= 1;
	out = in;
	for (i = 0; i < height; i++, in += width)
	{
		for (j = 0; j < width; j += 8, out += 4, in += 8)
		{
			out[0] = (in[0] + in[4] + in[width+0] + in[width+4])>>2;
			out[1] = (in[1] + in[5] + in[width+1] + in[width+5])>>2;
			out[2] = (in[2] + in[6] + in[width+2] + in[width+6])>>2;
			out[3] = (in[3] + in[7] + in[width+3] + in[width+7])>>2;
		}
	}
}


#if 0
/*
================
GL_BuildPalettedTexture
================
*/
void GL_BuildPalettedTexture (unsigned char *paletted_texture, unsigned char *scaled, int scaled_width, int scaled_height)
{
	int i;

	for ( i = 0; i < scaled_width * scaled_height; i++ )
	{
		unsigned int r, g, b, c;

		r = ( scaled[0] >> 3 ) & 31;
		g = ( scaled[1] >> 2 ) & 63;
		b = ( scaled[2] >> 3 ) & 31;

		c = r | ( g << 5 ) | ( b << 11 );

		paletted_texture[i] = glState.d_16to8table[c];

		scaled += 4;
	}
}
#endif


/*
===============
here starts modified code
by Heffo/changes by Nexus
===============
*/

static	int		upload_width, upload_height; //** DMP made local to module
static	qboolean uploaded_paletted;			//** DMP ditto

/*static qboolean IsPowerOf2 (int value)
{
	int i = 1;
	while (1) {
		if (value == i)
			return true;
		if (i > value)
			return false;
		i <<= 1;
	}
} */

/*
================
NearestPowerOf2
================
*/
int NearestPowerOf2 (int size)
{
	int i = 2;

	// NeVo - infinite loop bug-fix
//	if (size == 1)
	if (size < 2)	// FS: Better fix
		return size; 

	while (1) 
	{
		i <<= 1;
		if (size == i)
			return i;
		if ( (size > i) && (size < (i << 1)) ) 
		{
			if (size >= ((i + (i << 1))/2))
				return i << 1;
			else
				return i;
		}
	};
}


/*
===============
GL_Upload32

Returns has_alpha
===============
*/
qboolean GL_Upload32 (unsigned int *data, int width, int height, imagetype_t type)
{
	unsigned int	*scaled = NULL;
	int				scaled_width, scaled_height;
	int				i, c, comp, idealImgRes = 256, upscaleFactor = 0;
	qboolean		mipmap, hasAlpha, isNPOT, resampled = false;
	byte			*scan;

	mipmap = ( (type != it_pic) && (type != it_font) && (type != it_scrap) && (type != it_sky) );
	uploaded_paletted = false;

	// get best upscale size for old fonts
	if ( (type == it_font) && (width == 128) && (height == 128) && r_font_upscale->integer ) {
		idealImgRes = NearestPowerOf2(min(vid.width, vid.height));	// was / 2
		idealImgRes = min(idealImgRes, glConfig.max_texsize);
		idealImgRes = max(idealImgRes, 256);
	//	VID_Printf (PRINT_DEVELOPER, "GL_Upload32: ideal font res is %d.\n", idealImgRes);
	}
	// get best upscale size for scrap
	if ( (type == it_scrap) && r_scrap_upscale->integer ) {
		idealImgRes = NearestPowerOf2(min(vid.width, vid.height));
		idealImgRes = min(idealImgRes, glConfig.max_texsize);
		idealImgRes = max(idealImgRes, 256);
	//	VID_Printf (PRINT_DEVELOPER, "GL_Upload32: ideal scrap res is %d.\n", idealImgRes);
	}

	//
	// scan the texture for any non-255 alpha
	//
	c = width*height;
	scan = ((byte *)data) + 3;
	hasAlpha = false;
	for (i = 0; i < c; i++, scan += 4)
	{
		if ( *scan != 255 ) {
			hasAlpha = true;
			break;
		}
	}

	// Heffo - ARB Texture Compression
	qglHint(GL_TEXTURE_COMPRESSION_HINT_ARB, GL_NICEST);
	comp = (glState.texture_compression && (type != it_pic) && (type != it_font) && (type != it_scrap)) ? GL_COMPRESSED_RGBA_ARB : GL_RGBA;

	//
	// find sizes to scale to
	//
	if ( glConfig.arbTextureNonPowerOfTwo && (!mipmap || r_nonpoweroftwo_mipmaps->integer) ) {
		scaled_width = width;
		scaled_height = height;
		isNPOT = ( (NearestPowerOf2(width) != width) || (NearestPowerOf2(height) != height) );
	}
	else {
		scaled_width = NearestPowerOf2 (width);
		scaled_height = NearestPowerOf2 (height);
		isNPOT = false;
	}

	if (scaled_width > glConfig.max_texsize)
		scaled_width = glConfig.max_texsize;
	if (scaled_height > glConfig.max_texsize)
		scaled_height = glConfig.max_texsize;

	//
	// allow sampling down of the world textures for speed
	//
	if (mipmap && r_picmip->integer > 0)
	{
		int maxsize;

		if (r_picmip->integer == 1)		// clamp to 1024x1024
			maxsize = 1024;
		else if (r_picmip->integer == 2) // clamp to 512x512
			maxsize = 512;
		else if (r_picmip->integer == 3) // clamp to 256x256
			maxsize = 256;
		else								// clamp to 128x128
			maxsize = 128;

		while (1) {
			if (scaled_width <= maxsize && scaled_height <= maxsize)
				break;
			scaled_width >>= 1;
			scaled_height >>= 1;
		}
	//	scaled_width >>= r_picmip->integer;
	//	scaled_height >>= r_picmip->integer;
	}

	//
	// resample texture if needed
	//
	if ( ( (type == it_font) && r_font_upscale->integer ) || ( (type == it_scrap) && r_scrap_upscale->integer )
		&& (scaled_width == scaled_height) && ((scaled_width * 2) <= idealImgRes) )	// scale up fonts
	{
		while (1)
		{
			if ( ((scaled_width * 2) > idealImgRes) && ((scaled_height * 2) > idealImgRes) )
				break;
			if (upscaleFactor >= MAX_UPSAMPLE_FACTOR)	// don't go past 64x scaling
				break;
			scaled_width <<= 1;
			scaled_height <<= 1;
			upscaleFactor++;
		}
		if (upscaleFactor > 0)
		{
			upscaleFactor = min(upscaleFactor, MAX_UPSAMPLE_FACTOR);	// clamp to max upscale factor
			VID_Printf (PRINT_DEVELOPER, "GL_Upload32: scaling font or scrap image from %dx%d to %dx%d.\n", width, height, scaled_width, scaled_height);
			scaled = malloc((scaled_width * scaled_height) * 4);
			if (type == it_font)
				GL_UpscaleTexture (data, width, height, scaled, upscaleFactor, (r_font_upscale->integer >= 2));
			else
				GL_UpscaleTexture (data, width, height, scaled, upscaleFactor, (r_scrap_upscale->integer >= 2));
			resampled = true;
		}
		else {
			scaled_width = width;
			scaled_height = height;
			scaled = data;
			resampled = false;
		}
	}
	else if (scaled_width != width || scaled_height != height) {
		scaled = malloc((scaled_width * scaled_height) * 4);
		GL_ResampleTexture (data, width, height, scaled, scaled_width, scaled_height);
		resampled = true;
	}
	else {
		scaled_width = width;
		scaled_height = height;
		scaled = data;
		resampled = false;
	}

	if (!glState.gammaRamp)
		GL_LightScaleTexture (scaled, scaled_width, scaled_height, !mipmap );

	//
	// generate mipmaps and upload
	//
#ifdef USE_GLU_MIPMAP
	if (mipmap)
	{
		if (glState.sgis_mipmap) {
			qglTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP_SGIS, true);
			qglTexImage2D (GL_TEXTURE_2D, 0, comp, scaled_width, scaled_height, 0, GL_RGBA, GL_UNSIGNED_BYTE, scaled);
		} 
		else
			gluBuild2DMipmaps (GL_TEXTURE_2D, comp, scaled_width, scaled_height, GL_RGBA, GL_UNSIGNED_BYTE, scaled);
	} 
	else
		qglTexImage2D (GL_TEXTURE_2D, 0, comp, scaled_width, scaled_height, 0, GL_RGBA, GL_UNSIGNED_BYTE, scaled);

#else	// USE_GLU_MIPMAP
	qglTexImage2D (GL_TEXTURE_2D, 0, comp, scaled_width, scaled_height, 0, GL_RGBA, GL_UNSIGNED_BYTE, scaled);
	if (mipmap)
	{
		int				mip_width, mip_height, miplevel = 0;
		unsigned int	*mip_scaled = NULL;
		qboolean		mip_resampled = false;

/*		if (isNPOT)	// resample NPOT tetures to POT dimensions before mipping
		{
			mip_width = NearestPowerOf2 (scaled_width);
			mip_height = NearestPowerOf2 (scaled_height);
			mip_scaled = malloc((mip_width * mip_height) * 4);
			GL_ResampleTexture (scaled, scaled_width, scaled_height, mip_scaled, mip_width, mip_height);
			mip_resampled = true;
		}
		else {
			mip_width = scaled_width;
			mip_height = scaled_height;
			mip_scaled = scaled;
			mip_resampled = false;
		}
*/
		mip_width = scaled_width;	mip_height = scaled_height;
		mip_scaled = scaled;
		while (mip_width > 1 || mip_height > 1)
		{
			GL_MipMap ((byte *)mip_scaled, mip_width, mip_height);
			mip_width = max(mip_width>>1, 1);
			mip_height = max(mip_height>>1, 1);
			miplevel++;
			qglTexImage2D (GL_TEXTURE_2D, miplevel, comp, mip_width, mip_height, 0, GL_RGBA, GL_UNSIGNED_BYTE, mip_scaled);
		}

	//	if (mip_resampled)
	//		free (mip_scaled);
	}
#endif	// USE_GLU_MIPMAP

//	if (scaled_width != width || scaled_height != height)
	if (resampled)
		free (scaled);
	scaled = NULL;

	upload_width = scaled_width;	upload_height = scaled_height;

	qglTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, (mipmap) ? gl_filter_min : gl_filter_max);
	qglTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, gl_filter_max);

	// Set anisotropic filter if supported and enabled
	if (mipmap && glConfig.anisotropic && r_anisotropic->value)
		qglTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, r_anisotropic->value);

	return hasAlpha;
}


/*
===============
GL_Upload8

Returns has_alpha
===============
*/
qboolean GL_Upload8 (byte *data, int width, int height, imagetype_t type, unsigned int *palette)
{
//	unsigned int	trans[512*256];
	unsigned int	*trans = NULL;	// Knightmare- changed to dynamic allocation
	int				i, s;
	int				p;
	qboolean		has_alpha;	// Knightmare added

	// catch bad pointers
	if ( !data || !palette )
		return false;

	s = width * height;

//	if (s > sizeof(trans)/4)
//		VID_Error (ERR_DROP, "GL_Upload8: too large");

	trans = (unsigned int *)malloc(s*4);	// Knightmare- changed to dynamic allocation

	for (i = 0; i < s; i++)
	{
		p = data[i];
	//	trans[i] = d_8to24table[p];
		// Knightmare- Quake palette support
		trans[i] = palette[p];

		if (p == 255)
		{	// transparent, so scan around for another color
			// to avoid alpha fringes
			// FIXME: do a full flood fill so mips work...
			if (i > width && data[i-width] != 255)
				p = data[i-width];
			else if (i < s-width && data[i+width] != 255)
				p = data[i+width];
			else if (i > 0 && data[i-1] != 255)
				p = data[i-1];
			else if (i < s-1 && data[i+1] != 255)
				p = data[i+1];
			else
				p = 0;
			// copy rgb components
		//	((byte *)&trans[i])[0] = ((byte *)&d_8to24table[p])[0];
		//	((byte *)&trans[i])[1] = ((byte *)&d_8to24table[p])[1];
		//	((byte *)&trans[i])[2] = ((byte *)&d_8to24table[p])[2];
			// Knightmare- Quake palette support
			((byte *)&trans[i])[0] = ((byte *)&palette[p])[0];
			((byte *)&trans[i])[1] = ((byte *)&palette[p])[1];
			((byte *)&trans[i])[2] = ((byte *)&palette[p])[2];
		}
	}

//	return GL_Upload32 (trans, width, height, type);

	// Knightmare- changed to dynamic allocation
	has_alpha = GL_Upload32 (trans, width, height, type);

	free (trans);
	trans = NULL;

	return has_alpha;
	// end Knightmare
}


/*
================
R_UploadClassicSkyPic

Splits classic sky image into two pics
based on width/height, and uploads each
to texnum and texnum2 in the same image_t.
================
*/
void R_UploadClassicSkyPic (image_t *image, byte *pic, int width, int height, imagetype_t type, int bits)
{
	byte		*picSolid = NULL, *picAlpha = NULL;
	int			i, j, k, skyWidth, skyHeight;
	size_t		tmpBufSize, dstOfs, srcSolidOfs, srcAlphaOfs;

//	VID_Printf (PRINT_DEVELOPER, "R_LoadPic: loading %s as a classic sky texture\n", image->name);

	image->texnum2 = MAX_GLTEXTURES + (image - gltextures);
	if (width > height)		// Q1 sky image, alpha on left, diffuse on right
	{
		image->skyType = st_q1;
		// upload width is half due to split image
		skyWidth = width / 2;
		skyHeight = height;

		// alloc buffers for diffuse and alpha sections
		tmpBufSize = (bits == 8) ? (skyWidth * skyHeight) : (skyWidth * skyHeight * 4);
		picSolid = Z_Malloc (tmpBufSize);
		picAlpha = Z_Malloc (tmpBufSize);

		// copy pixels to temp buffers
		for (i = 0; i < skyHeight; i++)
		{
			for (j = 0; j < skyWidth; j++)
			{
				if (bits == 8) {
					picAlpha[i * skyWidth + j] = pic[i * width + j];
					picSolid[i * skyWidth + j] = pic[i * width + skyWidth + j];
				}
				else {
					dstOfs = (i * skyWidth + j) * 4;
					srcAlphaOfs = (i * width + j) * 4;
					srcSolidOfs = (i * width + skyWidth + j) * 4;
					for (k = 0; k < 4; k++) {
						picAlpha[dstOfs + k] = pic[srcAlphaOfs + k];
						picSolid[dstOfs + k] = pic[srcSolidOfs + k];
					}
				}
			}
		}
	}
	else	// N64 / PSX sky image, alpha on top, diffuse on bottom
	{
		image->skyType = st_n64;
		// upload height is half due to split image
		skyWidth = width;
		skyHeight = height / 2;

		// the bottom half is solid
		if (bits == 8)
			picSolid = pic + (skyWidth * skyHeight);
		else
			picSolid = pic + (skyWidth * skyHeight * 4);

		// the top half is alpha
		picAlpha = pic;
	}

	// upload the solid half
	GL_Bind (image->texnum);
	if (bits == 8)
		image->has_alpha = GL_Upload8 (picSolid, skyWidth, skyHeight, image->type, d_8to24table);
	else
		image->has_alpha = GL_Upload32 ((unsigned int *)picSolid, skyWidth, skyHeight, image->type);

	// upload the alpha half
	GL_Bind (image->texnum2);
	if (bits == 8)
		GL_Upload8 (picAlpha, skyWidth, skyHeight, image->type, d_8to24table);
	else
		GL_Upload32 ((unsigned int *)picAlpha, skyWidth, skyHeight, image->type);

	// free temp buffers
	if (image->skyType == st_q1) {
		Z_Free (picSolid);
		Z_Free (picAlpha);
	}
	picSolid = picAlpha = NULL;
}


/*
================
R_LoadPic

This is also used as an entry point for the generated notexture
Nexus  - changes for hires-textures
================
*/
image_t *R_LoadPic (const char *name, byte *pic, int width, int height, imagetype_t type, int bits)
{
	image_t		*image;
	int			i;
	// Nexus'added vars
	size_t		nameLen; 
	char		refName[128]; 

	// find a free image_t
	for (i = 0, image = gltextures; i < numgltextures; i++,image++)
	{
		if ( !image->texnum )
			break;
	}
	if (i == numgltextures)
	{
		if (numgltextures == MAX_GLTEXTURES)
			VID_Error (ERR_DROP, "MAX_GLTEXTURES");
		numgltextures++;
	}
	image = &gltextures[i];

	if (strlen(name) >= sizeof(image->name))
		VID_Error (ERR_DROP, "Draw_LoadPic: \"%s\" is too long", name);
	Q_strncpyz (image->name, sizeof(image->name), name);
	image->hash = Com_HashFileName(name, 0, false);	// Knightmare added
	image->registration_sequence = registration_sequence;

	image->width = width;
	image->height = height;
	image->type = type;
	image->is8Bit = (bits == 8);							// Knightmare added
	image->skyType = st_default;							// Knightmare added
	image->replace_scale_w = image->replace_scale_h = 1.0f; // Knightmare added

	if ( (type == it_skin) && (bits == 8) )
		R_FloodFillSkin (pic, width, height, d_8to24table);

	// replacement scaling hack for TGA/JPEG HUD images and skins
	// TODO: replace this with shaders as soon as they are supported
	nameLen = strlen(name); 
	Q_strncpyz (refName, sizeof(refName), name);

	// Load .pcx for size refereence, check if we have a tga/jpg/png pic
#ifdef PNG_SUPPORT
	if ( (nameLen >= 5) && ((type == it_pic) || (type == it_font)) && (!strcmp(refName+nameLen-4, ".tga") || !strcmp(refName+nameLen-4, ".png") || !strcmp(refName+nameLen-4, ".jpg")) )
#else	// PNG_SUPPORT
	if ( (nameLen >= 5) && ((type == it_pic) || (type == it_font)) && (!strcmp(refName+nameLen-4, ".tga") || !strcmp(refName+nameLen-4, ".jpg")) )
#endif	// PNG_SUPPORT
	{ 
		byte	*pcxPic = NULL, *pcxPalette = NULL;
		int		pcxWidth, pcxHeight;

		refName[nameLen-3] = 'p'; refName[nameLen-2] = 'c'; refName[nameLen-1] = 'x';	// replace extension
		R_LoadPCX (refName, &pcxPic, &pcxPalette, &pcxWidth, &pcxHeight);					// load .pcx file
		
		if ( pcxPic && (pcxWidth > 0) && (pcxHeight > 0) ) {
			image->replace_scale_w = (float)pcxWidth / image->width;
			image->replace_scale_h = (float)pcxHeight / image->height;
		}
		if (pcxPic)
			free (pcxPic);
		if (pcxPalette)
			free (pcxPalette);
	}	

	// load little pics into the scrap
	if ( (image->type == it_pic) && (bits == 8) && (image->width < 64) && (image->height < 64) )
	{
		int		x, y;
		int		i, j, k;
		int		texnum;

		texnum = Scrap_AllocBlock (image->width, image->height, &x, &y);
		if (texnum == -1)
			goto nonscrap;
	//	scrap_dirty = true;
		scrap_dirty[texnum] = true;
		scrap_check_dirty = true;

		// copy the texels into the scrap block
		k = 0;
		for (i = 0; i < image->height; i++)
			for (j = 0; j < image->width; j++, k++)
				scrap_texels[texnum][(y + i) * SCRAP_BLOCK_WIDTH + x + j] = pic[k];
		image->texnum = TEXNUM_SCRAPS + texnum;
		image->texnum2 = -1;
		image->scrap = true;
		image->has_alpha = true;
		image->sl = (x + 0.01) / (float)SCRAP_BLOCK_WIDTH;
		image->sh = (x + image->width - 0.01) / (float)SCRAP_BLOCK_WIDTH;
		image->tl = (y + 0.01) / (float)SCRAP_BLOCK_WIDTH;
		image->th = (y + image->height - 0.01) / (float)SCRAP_BLOCK_WIDTH;
	}
	else
	{
nonscrap:
		image->scrap = false;
		image->texnum = TEXNUM_IMAGES + (image - gltextures);
		image->texnum2 = -1;

		if (image->type == it_classic_sky) {	// classic, Q1-style skies for N64 & PSX maps
			R_UploadClassicSkyPic (image, pic, width, height, image->type, bits);
		}
		else {	// Standard image
			GL_Bind(image->texnum);
			if (bits == 8)
				image->has_alpha = GL_Upload8 (pic, width, height, image->type, d_8to24table);
			else
				image->has_alpha = GL_Upload32 ((unsigned int *)pic, width, height, image->type);
		}

		image->upload_width = upload_width;		// after power of 2 and scales
		image->upload_height = upload_height;
		image->paletted = uploaded_paletted;
		image->sl = 0;
		image->sh = 1;
		image->tl = 0;
		image->th = 1;
	}

	return image;
}


/*
================
R_LoadCustomPic

Loads embedded skins/textures using custom palette
Example filename: models/objects/tree.mdl_0.pcx
================
*/
image_t *R_LoadCustomPic (const char *name, byte *pic, int width, int height, imagetype_t type, int bits, unsigned int *palette)
{
	image_t		*image;
	int			i;
	size_t			nameLen; 
	char		replaceName[128];

	// catch 8-bit image with no specified palette
	if ( (bits == 8) && !palette ) {
		return NULL;
	}

	// TGA/PNG/JPG auto-replace
	nameLen = strlen(name);
	if ( (bits == 8) && ( !strcmp(name+nameLen-4, ".pcx") || !strcmp(name+nameLen-4, ".wal") ) )
	{
		Q_strncpyz (replaceName, sizeof(replaceName), name);
		replaceName[nameLen-3] = 't'; replaceName[nameLen-2] = 'g'; replaceName[nameLen-1] = 'a';
		image = R_FindImage (replaceName, type);	// will automatically fall back to .png and .jpg
		if (image != NULL) {
			return image;
		}
	}

	// find a free image_t
	for (i = 0, image = gltextures; i < numgltextures; i++, image++)
	{
		if ( !image->texnum )
			break;
	}
	if (i == numgltextures)
	{
		if (numgltextures == MAX_GLTEXTURES)
			VID_Error (ERR_DROP, "MAX_GLTEXTURES");
		numgltextures++;
	}
	image = &gltextures[i];

	if (strlen(name) >= sizeof(image->name))
		VID_Error (ERR_DROP, "Draw_LoadPic: \"%s\" is too long", name);
	Q_strncpyz (image->name, sizeof(image->name), name);
	image->hash = Com_HashFileName(name, 0, false);
	image->registration_sequence = registration_sequence;

	image->width = width;
	image->height = height;
	image->type = type;
	image->is8Bit = (bits == 8);
	image->skyType = st_default;
	image->replace_scale_w = image->replace_scale_h = 1.0f;

	if ( (type == it_skin) && (bits == 8) )
		R_FloodFillSkin (pic, width, height, palette);

	image->scrap = false;
	image->texnum = TEXNUM_IMAGES + (image - gltextures);
	image->texnum2 = -1;
	GL_Bind (image->texnum);
	if (bits == 8)
		image->has_alpha = GL_Upload8 (pic, width, height, image->type, palette);
	else
		image->has_alpha = GL_Upload32 ((unsigned int *)pic, width, height, image->type);
	image->upload_width = upload_width;		// after power of 2 and scales
	image->upload_height = upload_height;
	image->paletted = uploaded_paletted;
	image->sl = 0;
	image->sh = 1;
	image->tl = 0;
	image->th = 1;

	return image;
}


/*
================
R_LoadQuakePic

Loads embedded skins/textures using Quake palette
Example filename: models/objects/tree.mdl_0.pcx
================
*/
image_t *R_LoadQuakePic (const char *name, byte *pic, int width, int height, imagetype_t type, int bits)
{
	return R_LoadCustomPic (name, pic, width, height, type, bits, d_quakePalette);
}

//=======================================================

#define NUM_FAIL_IMAGES 1024

// store the names of last images that failed to load
imgNameList_t	r_failedImgList = {0};

/*
===============
R_AllocFailedImgList
===============
*/
void R_AllocFailedImgList (void)
{
	R_AllocImageNameList (&r_failedImgList, NUM_FAIL_IMAGES);
}

/*
===============
R_ClearFailedImgList
===============
*/
void R_ClearFailedImgList (void)
{
	R_ClearImageNameList (&r_failedImgList);
}

/*
===============
R_FreeFailedImgList
===============
*/
void R_FreeFailedImgList (void)
{
	R_FreeImageNameList  (&r_failedImgList);
}

/*
===============
R_CheckImgFailed
===============
*/
qboolean R_CheckImgFailed (const char *name)
{
	return R_CheckImageNameList (&r_failedImgList, name, NULL, NULL);
}

/*
===============
R_AddToFailedImgList
===============
*/
void R_AddToFailedImgList (const char *name)
{
	R_AddToImageNameList (&r_failedImgList, name, -1, -1);
}

//=======================================================

/*
================
R_LoadWal
================
*/
image_t *R_LoadWal (const char *name, imagetype_t type)
{
	byte		*data = NULL;
	miptex_t	*mt = NULL;
	dk_miptex_t	*dk_mt = NULL;
	int			width, height, ofs;
	image_t		*image;

	if ( !name || (name[0] == '\0') )
		return NULL;

	FS_LoadFile (name, (void **)&data);
	if ( !data )
	{
		if (type == it_wall)
			VID_Printf (PRINT_ALL, "R_FindImage: can't load %s\n", name);
	//	return glMedia.notexture;
		return NULL;
	}

	if (*data == DK_MIPTEX_VERSION)	// Daikatana .wal format
	{
		dk_mt = (dk_miptex_t *)data;
		width = LittleLong (dk_mt->width);
		height = LittleLong (dk_mt->height);
		ofs = LittleLong (dk_mt->offsets[0]);
	//	VID_Printf (PRINT_DEVELOPER, "R_LoadWal: loading %s as Daikatana .wal, width: %i height %i\n", name, width, height);

		if ( ( (type == it_wall) || (type == it_glowmap) ) && !Q_strncasecmp ((char *)name, "textures/", 9) ) {
			Draw_GetDKPalette (name, dk_mt, d_DKLevelPalette);
			image = R_LoadCustomPic (name, (byte *)dk_mt + ofs, width, height, type, 8, d_DKLevelPalette);
		}
		else {
			Draw_GetDKPalette (name, dk_mt, d_DKSkinPalette);
			image = R_LoadCustomPic (name, (byte *)dk_mt + ofs, width, height, type, 8, d_DKSkinPalette);
		}
	}
	else	// Q2 .wal format
	{
		mt = (miptex_t *)data;
		width = LittleLong (mt->width);
		height = LittleLong (mt->height);
		ofs = LittleLong (mt->offsets[0]);

		image = R_LoadPic (name, (byte *)mt + ofs, width, height, type, 8);
	}

	FS_FreeFile ((void *)data);

	return image;
}


/*
===============
R_PatchGlowmap_LoadWal

Loads raw image from wal for glowmap patching
Checks against passed target image width and height
===============
*/
unsigned int *R_PatchGlowmap_LoadWal (const char *imgFileName, int targetWidth, int targetHeight)
{
	int				i, s, p;
	int				patchWidth, patchHeight, ofs;
	byte			*data = NULL, *rawPic = NULL;
	miptex_t		*mt = NULL;
	dk_miptex_t		*dk_mt = NULL;
	unsigned int	*palette = NULL;
	unsigned int	*outImageBuf = NULL;

	FS_LoadFile (imgFileName, (void **)&data);
	if ( !data) {
		return NULL;
	}
	
	if (*data == DK_MIPTEX_VERSION)	// Daikatana .wal format
	{
		dk_mt = (dk_miptex_t *)data;
		patchWidth = LittleLong (dk_mt->width);
		patchHeight = LittleLong (dk_mt->height);
		ofs = LittleLong (dk_mt->offsets[0]);
		if ( !Q_strncasecmp ((char *)imgFileName, "textures/", 9) ) {
			Draw_GetDKPalette (imgFileName, dk_mt, d_DKLevelPalette);
			palette = d_DKLevelPalette;
		}
		else {
			Draw_GetDKPalette (imgFileName, dk_mt, d_DKSkinPalette);
			palette = d_DKSkinPalette;
		}
		rawPic = (byte *)dk_mt + ofs;

	}
	else	// Q2 .wal format
	{
		mt = (miptex_t *)data;
		patchWidth = LittleLong (mt->width);
		patchHeight = LittleLong (mt->height);
		ofs = LittleLong (mt->offsets[0]);
		palette = d_8to24table;
		rawPic = (byte *)mt + ofs;
	}

	// .wal dimensions must match glowmap
	if ( (patchWidth != targetWidth) || (patchHeight != targetHeight) ) {
		VID_Printf (PRINT_DEVELOPER, "R_PatchGlowmap: %s has wrong dimensions (%ix%i), should be (%ix%i)\n",
					imgFileName, patchWidth, patchHeight, targetWidth, targetHeight);
		FS_FreeFile ((void *)data);
		rawPic = data = NULL;
		return NULL;
	}
	
	// remove any transparent pixels from .wal image
	R_FloodFillSkin (rawPic, patchWidth, patchHeight, palette);

	// create our 32-bit patched image
	s = patchWidth * patchHeight;
	outImageBuf = (unsigned int *)malloc(s * 4);
	for (i = 0; i < s; i++) {
		p = rawPic[i];
		outImageBuf[i] = palette[p];
	}

	// free .wal data
	FS_FreeFile ((void *)data);
	rawPic = data = NULL;
	mt = NULL;
	dk_mt = NULL;
	
	return outImageBuf;
}


/*
===============
R_PatchGlowmap_Load32

Loads raw image from tga/png/jpg for glowmap patching
Checks against passed target image width and height
===============
*/
unsigned int *R_PatchGlowmap_Load32 (const char *imgFileName, int targetWidth, int targetHeight)
{
	int				patchWidth, patchHeight;
	size_t			len;
	char			extension[8];
	unsigned int	*outImageBuf = NULL;

	len = strlen(imgFileName);
	Q_strncpyz (extension, sizeof(extension), imgFileName + len - 3);

	if ( !Q_stricmp(extension, "tga") ) {
		R_LoadTGA (imgFileName, (byte **)&outImageBuf, &patchWidth, &patchHeight);
	}
	else if ( !Q_stricmp(extension, "png") ) {
		R_LoadPNG (imgFileName, (byte **)&outImageBuf, &patchWidth, &patchHeight);
	}
	else if ( !Q_stricmp(extension, "jpg") ) {
		R_LoadJPG (imgFileName, (byte **)&outImageBuf, &patchWidth, &patchHeight);
	}
	else {
		VID_Printf (PRINT_DEVELOPER, "R_PatchGlowmap_Load32: unsupported format specified for %s\n", imgFileName);
		return NULL;
	}
	
	if ( !outImageBuf )	{
		return NULL;
	}
	
	// image dimensions must match glowmap
	if ( (patchWidth != targetWidth) || (patchHeight != targetHeight) ) {
		VID_Printf (PRINT_DEVELOPER, "R_PatchGlowmap: %s has wrong dimensions (%ix%i), should be (%ix%i)\n",
					imgFileName, patchWidth, patchHeight, targetWidth, targetHeight);
		free (outImageBuf);
		outImageBuf = NULL;
		return NULL;
	}
		
	return outImageBuf;
}


/*
===============
R_PatchGlowmap

Patches Q2RR-format grayscale alpha
glowmaps to RGBA for additive blending
===============
*/
qboolean R_PatchGlowmap (const char *fileName, byte *inPic, int width, int height, byte **outPic)
{
	int				i, j, s;
	int				alphaPix;
	int				diffuseColor[3];
	float			alphaFrac;
	size_t			len;
	char			nonGlowFileName[MAX_QPATH];
	char			patchedFileName[MAX_QPATH];
	unsigned int	*patchImageBuf = NULL;

	// catch bad pointers or 0-length filename
	if ( !fileName || (fileName[0] == '\0') || !inPic || !outPic )
		return false;
	// catch bad image dimensions
	if ( (width  <= 0) || (height <= 0) )
		return false;
	
	Q_strncpyz (nonGlowFileName, sizeof(nonGlowFileName), fileName);
	Q_strlwr (nonGlowFileName);
	len = strlen(fileName);
	nonGlowFileName[len-9] = 0;
	Q_strncatz (nonGlowFileName, sizeof(nonGlowFileName), ".wal");

	// load the .wal image
	patchImageBuf = R_PatchGlowmap_LoadWal (nonGlowFileName, width, height);

	if ( !patchImageBuf )	// try loading .tga for N64 maps
	{
		COM_StripExtension (nonGlowFileName, nonGlowFileName, sizeof(nonGlowFileName));
		Q_strncatz (nonGlowFileName, sizeof(nonGlowFileName), ".tga");
		patchImageBuf = R_PatchGlowmap_Load32 (nonGlowFileName, width, height);

		if ( !patchImageBuf )	// last ditch, try .png
		{
			COM_StripExtension (nonGlowFileName, nonGlowFileName, sizeof(nonGlowFileName));
			Q_strncatz (nonGlowFileName, sizeof(nonGlowFileName), ".png");
			patchImageBuf = R_PatchGlowmap_Load32 (nonGlowFileName, width, height);
			if ( !patchImageBuf ) {
				if (developer->integer >= 2) {
					VID_Printf (PRINT_DEVELOPER, "R_PatchGlowmap: couldn't load %s\n", nonGlowFileName);
				}
				return false;
			}
		}
	}

	// apply grayscale glowmap as a mask to the patched image
	s = width * height;
	for (i = 0; i < s; i++)
	{
		alphaPix = inPic[i * 4 + 3] & 0xFF;
		alphaFrac = (float)alphaPix * DIV255;
		for (j = 0; j < 3; j++) {
			diffuseColor[j] = ((byte *)&patchImageBuf[i])[j] & 255;
			diffuseColor[j] *= alphaFrac;
			((byte *)&patchImageBuf[i])[j] = diffuseColor[j] & 255;
		}
	}
	*outPic = (byte *)patchImageBuf;

	// write out the patched glowmap as .tga for caching if enabled
	if ( (r_cache_patched_glowmaps->integer >= 1) && (Q_stricmp(FS_Savegamedir(), FS_Gamedir()) != 0) ) {
		Q_strncpyz (patchedFileName, sizeof(patchedFileName), fileName);
		Q_strlwr (patchedFileName);
		COM_StripExtension (patchedFileName, patchedFileName, sizeof(patchedFileName));
		COM_DefaultExtension (patchedFileName, sizeof(patchedFileName), ".tga");
		R_WriteTGA ((byte *)patchImageBuf, width, height, 4, patchedFileName, false, true, false);
	}

	if (developer->integer >= 2) {
		VID_Printf (PRINT_DEVELOPER, "R_PatchGlowmap: patched %s with %s\n", fileName, nonGlowFileName);
	}

	return true;
}


/*
===============
R_FindImage

Finds or loads the given image
===============
*/
image_t	*R_FindImage (const char *rawName, imagetype_t type)
{
	image_t			*image = NULL;
	int				i;
	size_t			len, len2;
	byte			*pic = NULL, *palette = NULL, *pic2 = NULL;
	int				width, height;
	unsigned int	hash;
	char			nameBuf[MAX_OSPATH], s[MAX_OSPATH];
	char			*name = NULL;
	qboolean		isGlowMap = false, hasAlphaChannel = false;
	qboolean		glowMerged = false;

	if ( !rawName || (rawName[0] == '\0') )
		return NULL;
	len = strlen(rawName);
	if (len < 5)
		return NULL;

	// fix up bad image paths
	Q_strncpyz (nameBuf, sizeof(nameBuf), rawName);
	len = strlen(nameBuf);
	for (i = 0; i < len; i++) {
		if ( nameBuf[i] == '\\' )
			nameBuf[i] = '/';
	}
	name = &nameBuf[0];

	// look for it
	hash = Com_HashFileName(name, 0, false);
	for (i = 0, image = gltextures; i < numgltextures; i++,image++)
	{
		if (hash == image->hash) {	// compare hash first
			if ( !strcmp(name, image->name) )
			{
				image->registration_sequence = registration_sequence;
				return image;
			}
		}
	}

	// don't try again to load an image that just failed
	if ( R_CheckImgFailed (name) )
	{
		if ( !strcmp(name+len-4, ".tga") )
		{
#ifdef PNG_SUPPORT
			// fall back to png
			Q_strncpyz (s, sizeof(s), name);
			s[len-3] = 'p'; s[len-2] = 'n'; s[len-1] = 'g';
			return R_FindImage(s,type);	
#else	// PNG_SUPPORT
			// fall back to jpg
			Q_strncpyz(s, sizeof(s), name);
			s[len-3] = 'j'; s[len-2] = 'p'; s[len-1] = 'g';
			return R_FindImage(s,type);
#endif	// PNG_SUPPORT
		}
#ifdef PNG_SUPPORT
		else if ( !strcmp(name+len-4, ".png") )
		{	// fall back to jpg
			Q_strncpyz (s, sizeof(s), name);
			s[len-3] = 'j'; s[len-2] = 'p'; s[len-1] = 'g';
			return R_FindImage(s,type);
		}
#endif	// PNG_SUPPORT
		else
			return NULL;
	}

	// MrG's automatic JPG & TGA loading
	// search for TGAs or JPGs to replace .pcx and .wal images
	if ( !strcmp(name+len-4, ".pcx") || !strcmp(name+len-4, ".wal") )
	{
		Q_strncpyz (s, sizeof(s), name);
		s[len-3] = 't'; s[len-2] = 'g'; s[len-1] = 'a';
		image = R_FindImage(s,type);
		if (image)
			return image;
	}

	// is this a glowmap?
	Q_strncpyz (s, sizeof(s), name);
	s[len-4] = '\0';
	len2 = strlen(s);
	if ( !strcmp(s+len2-5, "_glow") ) {
		isGlowMap = true;
	}

	//
	// load the pic from disk
	//
	if ( !strcmp(name+len-4, ".pcx") )
	{
		R_LoadPCX (name, &pic, &palette, &width, &height);
		if (pic)
			image = R_LoadPic (name, pic, width, height, type, 8);
		else
			image = NULL;
	}
	else if ( !strcmp(name+len-4, ".wal") )
	{
		image = R_LoadWal (name, type);
	}
	else if ( !strcmp(name+len-4, ".tga") )
	{
		R_LoadTGA (name, &pic, &width, &height);
		if (pic)
			image = R_LoadPic (name, pic, width, height, type, 32);
#ifdef PNG_SUPPORT
		else { // fall back to png
			R_AddToFailedImgList(name);
			Q_strncpyz (s, sizeof(s), name);
			s[len-3] = 'p'; s[len-2] = 'n'; s[len-1] = 'g';
			return R_FindImage(s,type);
		}
#else	// PNG_SUPPORT
		else { // fall back to jpg
			R_AddToFailedImgList(name);
			Q_strncpyz(s, sizeof(s), name);
			s[len-3] = 'j'; s[len-2] = 'p'; s[len-1] = 'g';
			return R_FindImage(s,type);
		}
#endif	// PNG_SUPPORT
	}
#ifdef PNG_SUPPORT
	else if ( !strcmp(name+len-4, ".png") )
	{
		hasAlphaChannel = R_LoadPNG (name, &pic, &width, &height);

		// convert Q2RR alpha-masked glowmaps to RGB additive layer
		// Nightdive and their weird glowmaps, sigh...
		if ( pic && isGlowMap && hasAlphaChannel ) {
			glowMerged = R_PatchGlowmap (name, pic, width, height, &pic2);
			if ( glowMerged && pic2 ) {
				free (pic);
				pic = pic2;
			}
		}

		if (pic)
			image = R_LoadPic (name, pic, width, height, type, 32);
		else { // fall back to jpg
			R_AddToFailedImgList(name);
			Q_strncpyz (s, sizeof(s), name);
			s[len-3] = 'j'; s[len-2] = 'p'; s[len-1] = 'g';
			return R_FindImage(s,type);
		}
	}
#endif	// PNG_SUPPORT
	else if ( !strcmp(name+len-4, ".jpg") ) // Heffo - JPEG support
	{
		R_LoadJPG (name, &pic, &width, &height);
		if (pic)
			image = R_LoadPic (name, pic, width, height, type, 32);
		else
			image = NULL;
	}
	else
		image = NULL;

	if ( !image ) {
		R_AddToFailedImgList (name);
	}
	else {
		// is this an alpha-masked glowmap?
	//	image->isAlphaGlowmap = (isGlowMap && hasAlphaChannel);
	}

	if (pic) {
		free (pic);
		pic = NULL;
	}
	if (palette) {
		free (palette);
		palette = NULL;
	}

	return image;
}


/*
===============
R_RegisterSkin
===============
*/
struct image_s *R_RegisterSkin (char *name)
{
	return R_FindImage (name, it_skin);
}


/*
================
R_FreeImage
================
*/
void R_FreeImage (image_t *image)
{
	qglDeleteTextures (1, &image->texnum);
	// also free texnum2 if set
	if (image->texnum2 >= 0) {
		qglDeleteTextures (1, &image->texnum2);
	}
	memset (image, 0, sizeof(*image));
}


/*
================
R_FreeUnusedImages

Any image that was not touched on this registration sequence
will be freed.
================
*/
void R_FreeUnusedImages (void)
{
	int		i;
	image_t	*image;

	// never free notexture or particle textures
	glMedia.noTexture->registration_sequence = registration_sequence;
	glMedia.whiteTexture->registration_sequence = registration_sequence;
	glMedia.distTextureARB->registration_sequence = registration_sequence;
	glMedia.distTextureARB_N64->registration_sequence = registration_sequence;
	glMedia.celShadeTexture->registration_sequence = registration_sequence;
#ifdef ROQ_SUPPORT
	glMedia.rawTexture->registration_sequence = registration_sequence;
#endif // ROQ_SUPPORT
	glMedia.envMapTexture->registration_sequence = registration_sequence;
	glMedia.sphereMapTexture->registration_sequence = registration_sequence;
	glMedia.shellTexture->registration_sequence = registration_sequence;
	glMedia.flareTexture->registration_sequence = registration_sequence;
	glMedia.causticWaterTexture->registration_sequence = registration_sequence;
	glMedia.causticSlimeTexture->registration_sequence = registration_sequence;
	glMedia.causticLavaTexture->registration_sequence = registration_sequence;
	glMedia.particleBeam->registration_sequence = registration_sequence;

	for (i = 0; i < PARTICLE_TYPES; i++) {
		if (glMedia.particleTextures[i]) // don't mess with null ones silly :p
			glMedia.particleTextures[i]->registration_sequence = registration_sequence;
	}

	for (i = 0, image = gltextures; i < numgltextures; i++, image++)
	{
		if (image->registration_sequence == registration_sequence)
			continue;		// used this sequence
		if ( !image->registration_sequence )
			continue;		// free image_t slot
		if ( (image->type == it_pic) || (image->type == it_font) || (image->type == it_scrap) )
			continue;		// don't free pics or fonts

		// free it
	/*	qglDeleteTextures (1, &image->texnum);
		// also free texnum2 if set
		if (image->texnum2 >= 0) {
			qglDeleteTextures (1, &image->texnum2);
		}
		memset (image, 0, sizeof(*image)); */
		R_FreeImage (image);
	}
}


/*
===============
Draw_GetPalette
===============
*/
int Draw_GetPalette (void)
{
	int				i;
	int				r, g, b;
	unsigned int	v;
	byte			*pic, *pal;
	int				width, height;

	// get the palette

	R_LoadPCX ("pics/colormap.pcx", &pic, &pal, &width, &height);
	if (!pal)
		VID_Error (ERR_FATAL, "Couldn't load pics/colormap.pcx");

	for (i = 0; i < 256; i++)
	{
		r = pal[i*3+0];
		g = pal[i*3+1];
		b = pal[i*3+2];
		
		v = (255<<24) + (r<<0) + (g<<8) + (b<<16);
		d_8to24table[i] = LittleLong(v);
	}

	d_8to24table[255] &= LittleLong(0xffffff);	// 255 is transparent

	free (pic);
	free (pal);

	return 0;
}


/*
===============
Draw_GetQuakePalette

Loads Quake Palette for MDL models
===============
*/
void Draw_GetQuakePalette (void)
{
	int				i, len;
	int				r, g, b;
	unsigned int	v;
	byte			*pal;
	qboolean		useDefaultPal = false;

	len = FS_LoadFile ("gfx/palette.lmp", &pal);
	if ( !pal ) {
		VID_Printf (PRINT_DEVELOPER, "gfx/palette.lmp not found, using internal default\n");
		useDefaultPal = true;
	}
	else if (len < 768) {
		VID_Printf (PRINT_DEVELOPER, "gfx/palette.lmp has wrong size, using internal default\n");
		FS_FreeFile (pal);
		useDefaultPal = true;
	}

	if ( useDefaultPal ) {
		pal = (byte *)default_quakePal;
	}

	for (i = 0; i < 256; i++)
	{
		r = pal[i*3+0];
		g = pal[i*3+1];
		b = pal[i*3+2];
		v = (255<<24) + (r<<0) + (g<<8) + (b<<16);
		d_quakePalette[i] = LittleLong(v);
	}
	d_quakePalette[255] &= LittleLong(0xffffff);	// 255 is transparent

	if ( !useDefaultPal ) {
		FS_FreeFile (pal);
		VID_Printf (PRINT_DEVELOPER, "Sucessfully loaded gfx/palette.lmp\n");
	}
}


/*
===============
Draw_InitDKPalette

Inits Palette for Daikatana .wal images
===============
*/
void Draw_InitDKPalette (void)
{
	memset (d_DKSkinPalette, 0, sizeof(d_DKSkinPalette));
	memset (d_DKLevelPalette, 0, sizeof(d_DKLevelPalette));
	memset (d_DKLevelPalettePath, 0, sizeof(d_DKLevelPalettePath));
}


/*
===============
Draw_GetDKPalette

Loads Palette for Daikatana .wal images
===============
*/
void Draw_GetDKPalette (const char *name, dk_miptex_t *dk_mt, unsigned int *dest_palette)
{
	size_t			len;
	int				i, r, g, b;
	unsigned int	v;
	int				bmpWidth, bmpHeight, bmpBits;
	byte			*bmpPic = NULL, *bmpPalette = NULL;
	byte			*pal = NULL;
	char			paletteDir[MAX_QPATH];
	char			palettePath[MAX_QPATH];
	qboolean		useExternalPal = false;

	// catch bad pointers
	if ( !name || !dk_mt || !dest_palette )
		return;

	if (dest_palette == d_DKLevelPalette)
	{
		len = strlen(d_DKLevelPalettePath);
		COM_FilePath ((char *)name, paletteDir, sizeof(paletteDir));
		Com_sprintf (palettePath, sizeof(palettePath), "%s/colormap.bmp", paletteDir);

		// check if this palette is already loaded
		if ( (len > 0) && !Q_stricmp(paletteDir, d_DKLevelPalettePath) ) {
		//	VID_Printf (PRINT_DEVELOPER, "DK palette %s already loaded\n", palettePath);
			return;
		}

		R_LoadBMP (palettePath, &bmpPic, &bmpPalette, &bmpWidth, &bmpHeight, &bmpBits);

		if ( !bmpPic ) {
			pal = dk_mt->palette;
			VID_Printf (PRINT_DEVELOPER, "%s not found, using DK .wal internal palette\n", palettePath);
		}
		else {
			pal = bmpPalette;
			useExternalPal = true;
			Q_strncpyz (d_DKLevelPalettePath, sizeof(d_DKLevelPalettePath), paletteDir);
		}
	}
	else {
		pal = dk_mt->palette;
	}

	for (i = 0; i < 256; i++)
	{
		r = pal[i*3+0];
		g = pal[i*3+1];
		b = pal[i*3+2];
		v = (255<<24) + (r<<0) + (g<<8) + (b<<16);
		dest_palette[i] = LittleLong(v);
	}
	dest_palette[255] &= LittleLong(0xffffff);	// 255 is transparent

	if ( useExternalPal ) {
		if (bmpPic)
			free (bmpPic);
		if (bmpPalette)
			free (bmpPalette);
		VID_Printf (PRINT_DEVELOPER, "Sucessfully loaded DK level palette from %s\n", palettePath);
	}
}


/*
===============
R_InitImages
===============
*/
void R_InitImages (void)
{
	int		i, j;
	float	g = vid_gamma->value;

	// Knightmare- reinitialize these after a vid_restart
	// this is needed because the renderer is no longer a DLL
	gl_filter_min = GL_LINEAR_MIPMAP_NEAREST;
	gl_filter_max = GL_LINEAR;

	registration_sequence = 1;

	// init intensity conversions
	// added Vic's RGB brightening
	if (glConfig.mtexcombine)
		r_intensity = Cvar_Get ("r_intensity", "1", 0);
	else
		r_intensity = Cvar_Get ("r_intensity", "2", 0);
	Cvar_SetDescription ("r_intensity", "Sets intensity value for gamma table.  Value range is >= 1.");

	if ( r_intensity->value <= 1 )
		Cvar_Set( "r_intensity", "1" );

	glState.inverse_intensity = 1 / r_intensity->value;

	// Knightmare- alloc & clear failed image list
	R_AllocFailedImgList ();
	R_ClearFailedImgList ();

	Draw_GetPalette ();

	Draw_GetQuakePalette ();	// Knightmare- load Quake palette

	Draw_InitDKPalette ();		// Knightmare- load Daikatana palette

#if 0
	if (qglColorTableEXT)
	{
		FS_LoadFile( "pics/16to8.dat", &glState.d_16to8table );
		if ( !glState.d_16to8table )
			VID_Error( ERR_FATAL, "Couldn't load pics/16to8.pcx");
	}
#endif

	if (glConfig.rendType == GLREND_VOODOO)
	{
		g = 1.0F;
	}

	for ( i = 0; i < 256; i++ )
	{
		if ( g == 1 )
		{
			gammatable[i] = i;
		}
		else
		{
			float inf;

			inf = 255 * pow ( (i+0.5)/255.5 , g ) + 0.5;
			if (inf < 0)
				inf = 0;
			if (inf > 255)
				inf = 255;
			gammatable[i] = inf;
		}
	}

	for (i = 0; i < 256; i++)
	{
		j = i*r_intensity->value;
		if (j > 255)
			j = 255;
		intensitytable[i] = j;
	}

	R_Upscale_Init ();

	R_InitBloomTextures (); // BLOOMS
}

/*
===============
R_FreePic
by Knightmare
Frees a single pic
===============
*/
void R_FreePic (char *name)
{
	int		i;
	image_t	*image;

	for (i = 0, image = gltextures; i < numgltextures; i++, image++)
	{
		if ( !image->registration_sequence )
			continue;		// free image_t slot
		if (image->type != it_pic)
			continue;		// only free pics
		if ( !strcmp(name, image->name) )
		{	// free it
		/*	qglDeleteTextures (1, &image->texnum);
			// also free texnum2 if set
			if (image->texnum2 >= 0) {
				qglDeleteTextures (1, &image->texnum2);
			}
			memset (image, 0, sizeof(*image)); */
			R_FreeImage (image);
			return; //we're done here
		}
	}
}

/*
===============
R_ShutdownImages
===============
*/
void R_ShutdownImages (void)
{
	int		i;
	image_t	*image;

	for (i = 0, image = gltextures; i < numgltextures; i++, image++)
	{
		if ( !image->registration_sequence )
			continue;		// free image_t slot

		// free it
	/*	qglDeleteTextures (1, &image->texnum);
		// also free texnum2 if set
		if (image->texnum2 >= 0) {
			qglDeleteTextures (1, &image->texnum2);
		}
		memset (image, 0, sizeof(*image)); */
		R_FreeImage (image);
	}

	R_FreeFailedImgList ();		// free failed image list
}
