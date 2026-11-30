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

// r_image_formats.c

#include "r_local.h"

#ifdef _WIN32

#include "../libraries/jpeg/jpeglib.h"
#ifdef PNG_SUPPORT
#include "../libraries/png/png.h"
#endif	// PNG_SUPPORT

#else // _WIN32

#include <jpeglib.h>
#ifdef PNG_SUPPORT
#include <png.h>
#endif	// PNG_SUPPORT

#endif // _WIN32

/*
=================================================================

PCX LOADING

=================================================================
*/

/*
==============
LoadPCX
==============
*/
void R_LoadPCX (const char *filename, byte **pic, byte **palette, int *width, int *height)
{
	byte	*raw;
	pcx_t	*pcx;
	int		x, y;
	int		len;
	int		dataByte, runLength;
	byte	*out, *pix;

	*pic = NULL;
	*palette = NULL;

	//
	// load the file
	//
	len = FS_LoadFile (filename, (void **)&raw);
	if (!raw)
	{	// Knightmare- skip this unless developer >= 2 because it spams the console
		if (developer->integer > 1)
			VID_Printf (PRINT_DEVELOPER, "Bad pcx file %s\n", filename);
		return;
	}

	//
	// parse the PCX file
	//
	pcx = (pcx_t *)raw;

    pcx->xmin = LittleShort(pcx->xmin);
    pcx->ymin = LittleShort(pcx->ymin);
    pcx->xmax = LittleShort(pcx->xmax);
    pcx->ymax = LittleShort(pcx->ymax);
    pcx->hres = LittleShort(pcx->hres);
    pcx->vres = LittleShort(pcx->vres);
    pcx->bytes_per_line = LittleShort(pcx->bytes_per_line);
    pcx->palette_type = LittleShort(pcx->palette_type);

	raw = &pcx->data;

	if (pcx->manufacturer != 0x0a
		|| pcx->version != 5
		|| pcx->encoding != 1
		|| pcx->bits_per_pixel != 8
	// Knightmare- increased max supported size to 4096x4096
		|| pcx->xmax >= 4096	// was 640
		|| pcx->ymax >= 4096)	// was 480
	{
		VID_Printf (PRINT_ALL, "Bad pcx file %s\n", filename);
		return;
	}

	out = malloc ( (pcx->ymax+1) * (pcx->xmax+1) );

	*pic = out;

	pix = out;

	if (palette)
	{
		*palette = malloc(768);
		memcpy (*palette, (byte *)pcx + len - 768, 768);
	}

	if (width)
		*width = pcx->xmax+1;
	if (height)
		*height = pcx->ymax+1;

	for (y = 0; y <= pcx->ymax; y++, pix += pcx->xmax+1)
	{
		for (x = 0; x <= pcx->xmax; )
		{
			dataByte = *raw++;

			if ((dataByte & 0xC0) == 0xC0)
			{
				runLength = dataByte & 0x3F;
				dataByte = *raw++;
			}
			else
				runLength = 1;

			while(runLength-- > 0)
				pix[x++] = dataByte;
		}

	}

	if ( raw - (byte *)pcx > len)
	{
		VID_Printf (PRINT_DEVELOPER, "PCX file %s was malformed", filename);
		free (*pic);
		*pic = NULL;
	}

	FS_FreeFile (pcx);
}

/*
============================================================================

BMP LOADING

============================================================================
*/

#define BMP_ID	(('M'<<8)+'B')	// little-endian "BM"

#define BMP_COMP_NONE	0
#define BMP_COMP_RLE4	2
#define BMP_COMP_RLE8	1

typedef struct {
	unsigned char	b;
	unsigned char	g;
	unsigned char	r;
	unsigned char	u;				// unused / reserved
} bmpPalElem_t;

typedef struct {
	unsigned int	hdrSize;
	int				width;
	int				height;
	unsigned short	numPlanes;
	unsigned short	bitsPerPixel;
	unsigned int	compression;
	unsigned int	imageSize;
	int				hRes;
	int				yRes;
	unsigned int	numColorsUsed;
	unsigned int	numColorsImportant;
} bmpInfoHeader_t;

typedef struct {
//	unsigned short	bmpType;		// signature- "BM", skipped here due to padding
	unsigned int	bmpSize;		// file size in bytes
	unsigned int	bmpReserved;	// 0
	unsigned int	bmpOffset;		// offset to bitmap
} bmpHeader_t;

/*
==============
R_BMPParseLine
==============
*/
static qboolean R_BMPParseLine (byte **bufPtr, byte *scanLine, int pixBytes, int lineWidth, unsigned int compressionType)
{
	int		i, j, numBytes, tmp;

	switch (compressionType)
	{
	case BMP_COMP_NONE:
		if (pixBytes == 1)
		{
			numBytes = ((lineWidth + 3) / 4) * 4;
			memcpy (scanLine, *bufPtr, lineWidth);
			*bufPtr += lineWidth;
			numBytes -= lineWidth;
			while (numBytes-- > 0) {
				*bufPtr++;
			}
			return true;
		}
		else if (pixBytes == 3)
		{
			numBytes = (((lineWidth * 3) + 3) / 4) * 4;
			memcpy (scanLine, *bufPtr, lineWidth * 3);
			*bufPtr += lineWidth;
			numBytes -= (lineWidth * 3);
			while (numBytes-- > 0) {
				*bufPtr++;
			}

			// swap bgr to rgb
			for (i = 0, j = 0; i < lineWidth; i++, j += 3) {
				tmp = scanLine[j];
				scanLine[j] = scanLine[j + 2];
				scanLine[j + 2] = tmp;
			}
			return true;
		}
		else {
			printf ("Unsupported pixBytes (%i).  This shouldn't happen\n", pixBytes);
			return false;
		}
	case BMP_COMP_RLE8:
		VID_Printf (PRINT_DEVELOPER, "RLE8 not supported.\n");
		return false;
	case BMP_COMP_RLE4:
		VID_Printf (PRINT_DEVELOPER, "RLE4 not supported.\n");
		return false;
	default:
		VID_Printf (PRINT_DEVELOPER, "Unknown BMP compression type.\n");
	}

	return false;
}

/*
==============
R_LoadBMP
==============
*/
void R_LoadBMP (const char *filename, byte **pic, byte **palette, int *width, int *height, int *bpp)
{
	bmpHeader_t		*pBmp;
	bmpInfoHeader_t	*pBmpInfo;
	int				i, rowBytes, pixBytes;
	size_t			len, destOfs, destRowSize;
	unsigned short	bmpType;
	byte			*raw = NULL, *localPic = NULL, *localPal = NULL, *ptr = NULL, *scanLine = NULL;

	if ( !filename || (filename[0] == '\0') || !pic || !palette || !width || !height || !palette )
		return;

	*bpp = 0;
	*width = 0;
	*height = 0;
	*pic = NULL;
	*palette = NULL;

	//
	// load the file
	//
	len = FS_LoadFile ((char *)filename, (void **)&raw);

	if ( !raw || (len == -1) ) {
		VID_Printf (PRINT_DEVELOPER, "Unable to open %s.\n", filename);
		return;
	}

	//
	// parse the BMP file
	//
	ptr = raw;

	// check id
	bmpType = ((ptr[1] << 8) + ptr[0]);
	if (bmpType != BMP_ID) {
		VID_Printf (PRINT_DEVELOPER, "Invalid BMP file: %s\nBMP ID is %x, should be %x\n", filename, bmpType, BMP_ID);
		free (raw);
		return;
	}

	// read headers
	ptr += sizeof(bmpType);
	pBmp = (bmpHeader_t *)ptr;
	ptr += sizeof(bmpHeader_t);
	pBmpInfo = (bmpInfoHeader_t *)ptr;
	ptr += sizeof(bmpInfoHeader_t);

	if (pBmpInfo->hdrSize != sizeof(bmpInfoHeader_t)) {
		VID_Printf (PRINT_DEVELOPER, "Only info type bitmaps supported.\n");
		free (raw);
		return;
	}

	*bpp = pBmpInfo->bitsPerPixel;
	*width = pBmpInfo->width;
	*height = pBmpInfo->height;

	// only 8 and 24-bit bmp files are supported
	if (pBmpInfo->bitsPerPixel == 8)
		pixBytes = 1;
	else if (pBmpInfo->bitsPerPixel == 24)
		pixBytes = 3;
	else {
		VID_Printf (PRINT_DEVELOPER, "BPP %i is not supported.\n", pBmpInfo->bitsPerPixel);
		free (raw);
		return;
	}

	// load palette for 8-bit images
	if (pixBytes == 1)
	{
		bmpPalElem_t *pal = NULL;

		localPal = malloc(768);
		*palette = localPal;

		for (i = 0; i < 256; i++)
		{
			pal = (bmpPalElem_t *)ptr;
			localPal[i * 3 + 0] = pal->r;
			localPal[i * 3 + 1] = pal->g;
			localPal[i * 3 + 2] = pal->b;

			ptr += sizeof(bmpPalElem_t);
		}
	}

	// move to start of image data
	ptr = raw + pBmp->bmpOffset;

	// alloc scanline
	rowBytes = (((pBmpInfo->width * pixBytes) + 3) / 4) * 4;
	scanLine = malloc(rowBytes);

	// alloc data for decoded bitmap
	localPic = malloc(pBmpInfo->width * pBmpInfo->height * pixBytes);
	*pic = localPic;

	// read each scanline of image
	for (i = 0; i < pBmpInfo->height; i++) {
		R_BMPParseLine (&ptr, scanLine, pixBytes, pBmpInfo->width, pBmpInfo->compression);
		destOfs = pBmpInfo->width * pixBytes * (pBmpInfo->height - i - 1);
		destRowSize = pBmpInfo->width * pixBytes;
		memcpy (&localPic[destOfs], scanLine, destRowSize);
	}

	// free temp buffers
	if (scanLine)
		free (scanLine);
	if (raw)
		FS_FreeFile (raw);
}

/*
=========================================================

TARGA LOADING

=========================================================
*/

// Definitions for image types
#define TGA_Null		0   // no image data
#define TGA_Map			1   // Uncompressed, color-mapped images
#define TGA_RGB			2   // Uncompressed, RGB images
#define TGA_Mono		3   // Uncompressed, black and white images
#define TGA_RLEMap		9   // Runlength encoded color-mapped images
#define TGA_RLERGB		10   // Runlength encoded RGB images
#define TGA_RLEMono		11   // Compressed, black and white images
#define TGA_CompMap		32   // Compressed color-mapped data, using Huffman, Delta, and runlength encoding
#define TGA_CompMap4	33   // Compressed color-mapped data, using Huffman, Delta, and runlength encoding. 4-pass quadtree-type process
// Definitions for interleave flag
#define TGA_IL_None		0   // non-interleaved
#define TGA_IL_Two		1   // two-way (even/odd) interleaving
#define TGA_IL_Four		2   // four way interleaving
#define TGA_IL_Reserved	3   // reserved
// Definitions for origin flag
#define TGA_O_UPPER		0   // Origin in lower left-hand corner
#define TGA_O_LOWER		1   // Origin in upper left-hand corner
#define MAXCOLORS		16384

typedef struct _TargaHeader {
	unsigned char 	id_length, colormap_type, image_type;
	unsigned short	colormap_index, colormap_length;
	unsigned char	colormap_size;
	unsigned short	x_origin, y_origin, width, height;
	unsigned char	pixel_size, attributes;
} TargaHeader;

#if 1

/*
=============
R_LoadTGA
NiceAss: LoadTGA() from Q2Ice, it supports more formats
=============
*/
void R_LoadTGA (const char *filename, byte **pic, int *width, int *height)
{
	int				w, h, x, y, i, temp1, temp2;
	int				realrow, truerow, baserow, interleave, origin;
	int				pixel_size, map_idx, RLE_count, RLE_flag;
	size_t			picSize;
	qboolean		isColorMapped, RL_encoded; 
	TargaHeader		header;
	byte			tmp[2], r, g, b, a, j, k, l;
	byte			*data, *pdata, *dst, *ColorMap;

	if ( !filename || (filename[0] == '\0') )
		return;

	// load file
	FS_LoadFile (filename, &data);
	if (!data)
	{	// Knightmare- skip this unless developer >= 2 because it spams the console
		if (developer->integer > 1)
			VID_Printf (PRINT_DEVELOPER, "R_LoadTGA (%s): Bad tga file\n", filename);
		return;
	}

	pdata = data;

	header.id_length = *pdata++;
	header.colormap_type = *pdata++;
	header.image_type = *pdata++;

	tmp[0] = pdata[0];
	tmp[1] = pdata[1];
	header.colormap_index = LittleShort( *((short *)tmp) );
	pdata += 2;
	tmp[0] = pdata[0];
	tmp[1] = pdata[1];
	header.colormap_length = LittleShort( *((short *)tmp) );
	pdata += 2;
	header.colormap_size = *pdata++;
	header.x_origin = LittleShort( *((short *)pdata) );
	pdata += 2;
	header.y_origin = LittleShort( *((short *)pdata) );
	pdata += 2;
	header.width = LittleShort( *((short *)pdata) );
	pdata += 2;
	header.height = LittleShort( *((short *)pdata) );
	pdata += 2;
	header.pixel_size = *pdata++;
	header.attributes = *pdata++;

	if ( header.id_length )
		pdata += header.id_length;

	// validate TGA type
	switch ( header.image_type )
	{
	case TGA_Map:
	case TGA_RGB:
	case TGA_Mono:
	case TGA_RLEMap:
	case TGA_RLERGB:
	case TGA_RLEMono:
		break;
	default:
		FS_FreeFile (data);
	//	VID_Error ( ERR_DROP, "R_LoadTGA: Only type 1 (map), 2 (RGB), 3 (mono), 9 (RLEmap), 10 (RLERGB), 11 (RLEmono) TGA images supported\n" );
		VID_Printf (PRINT_ALL, "R_LoadTGA (%s): Only type 1 (map), 2 (RGB), 3 (mono), 9 (RLEmap), 10 (RLERGB), 11 (RLEmono) TGA images supported\n", filename);
		return;
	}

	// validate color depth
	switch ( header.pixel_size )
	{
	case 8:
	case 15:
	case 16:
	case 24:
	case 32:
		break;
	default:
		FS_FreeFile (data);
	//	VID_Error ( ERR_DROP, "R_LoadTGA: Only 8, 15, 16, 24 and 32 bit images (with colormaps) supported\n" );
		VID_Printf (PRINT_ALL, "R_LoadTGA (%s): Only 8, 15, 16, 24 and 32 bit images (with colormaps) supported\n", filename);
		return;
	}

   r = g = b = a = l = 0;

   // if required, read the color map information
   ColorMap = NULL;
   isColorMapped = ( (header.image_type == TGA_Map) || (header.image_type == TGA_RLEMap) /*|| (header.image_type == TGA_CompMap) || (header.image_type == TGA_CompMap4)*/ )
					&& (header.colormap_type == 1);
   if ( isColorMapped )
   {
		// validate colormap size
		switch( header.colormap_size )
		{
		case 8:
		case 16:
		case 24:
		case 32:
			break;
		default:
			FS_FreeFile (data);
		//	VID_Error ( ERR_DROP, "R_LoadTGA: Only 8, 16, 24 and 32 bit colormaps supported\n" );
			VID_Printf (PRINT_ALL, "R_LoadTGA (%s): Only 8, 16, 24 and 32 bit colormaps supported\n", filename);
			return;
		}

		temp1 = header.colormap_index;
		temp2 = header.colormap_length;
		if ( (temp1 + temp2 + 1) >= MAXCOLORS ) {
			FS_FreeFile (data);
			VID_Printf (PRINT_ALL, "R_LoadTGA (%s): Color map exceeds %i colors\n", filename, MAXCOLORS);
			return;
		}
		ColorMap = (byte *)malloc(MAXCOLORS * 4);
		map_idx = 0;
		for ( i = temp1; i < temp1 + temp2; ++i, map_idx += 4 )
		{
			// read appropriate number of bytes, break into rgb & put in map
			switch ( header.colormap_size )
			{
			case 8:
				r = g = b = *pdata++;
				a = 255;
				break;
				case 15:
				j = *pdata++;
				k = *pdata++;
				l = ((unsigned int) k << 8) + j;
				r = (byte) ( ((k & 0x7C) >> 2) << 3 );
				g = (byte) ( (((k & 0x03) << 3) + ((j & 0xE0) >> 5)) << 3 );
				b = (byte) ( (j & 0x1F) << 3 );
				a = 255;
				break;
			case 16:
				j = *pdata++;
				k = *pdata++;
				l = ((unsigned int) k << 8) + j;
				r = (byte) ( ((k & 0x7C) >> 2) << 3 );
				g = (byte) ( (((k & 0x03) << 3) + ((j & 0xE0) >> 5)) << 3 );
				b = (byte) ( (j & 0x1F) << 3 );
				a = (k & 0x80) ? 255 : 0;
				break;
			case 24:
				b = *pdata++;
				g = *pdata++;
				r = *pdata++;
				a = 255;
				l = 0;
				break;
			case 32:
				b = *pdata++;
				g = *pdata++;
				r = *pdata++;
				a = *pdata++;
				l = 0;
				break;
			}
			ColorMap[map_idx + 0] = r;
			ColorMap[map_idx + 1] = g;
			ColorMap[map_idx + 2] = b;
			ColorMap[map_idx + 3] = a;
		}
	}

   // check run-length encoding
   RL_encoded = (header.image_type == TGA_RLEMap) || (header.image_type == TGA_RLERGB) || (header.image_type == TGA_RLEMono);
   RLE_count = 0;
   RLE_flag = 0;

   w = header.width;
   h = header.height;

   if ( width )
	   *width = w;
   if ( height )
	   *height = h;

   picSize = w * h * 4;
   *pic = (byte *)malloc(picSize);
   memset (*pic, 0, picSize);

   // read the Targa file body and convert to portable format
   pixel_size = header.pixel_size;
   origin = (header.attributes & 0x20) >> 5;
   interleave = (header.attributes & 0xC0) >> 6;
   truerow = 0;
   baserow = 0;
   for (y = 0; y < h; y++)
   {
	   realrow = truerow;
	   if (origin == TGA_O_UPPER)
		   realrow = h - realrow - 1;

	   dst = *pic + realrow * w * 4;

	   for ( x = 0; x < w; x++ )
	   {
		   // check if run length encoded
		   if ( RL_encoded )
		   {
			   if ( !RLE_count )
			   {
				   // have to restart run
				   i = *pdata++;
				   RLE_flag = (i & 0x80);
				   if ( !RLE_flag ) {
					   // stream of unencoded pixels
					   RLE_count = i + 1;
				   }
				   else {
					   // single pixel replicated
					   RLE_count = i - 127;
				   }
				   // decrement count & get pixel
				   --RLE_count;
			   }
			   else {
				   // have already read count & (at least) first pixel
				   --RLE_count;
				   if ( RLE_flag )
					   // replicated pixels
					   goto PixEncode;
			   }
		   }

		 // read appropriate number of bytes, break into RGB
		 switch( pixel_size ) {
			case 8:
				r = g = b = l = *pdata++;
				a = 255;
				break;
			case 15:
				j = *pdata++;
				k = *pdata++;
				l = ((unsigned int) k << 8) + j;
				r = (byte) ( ((k & 0x7C) >> 2) << 3 );
				g = (byte) ( (((k & 0x03) << 3) + ((j & 0xE0) >> 5)) << 3 );
				b = (byte) ( (j & 0x1F) << 3 );
				a = 255;
				break;
			case 16:
				j = *pdata++;
				k = *pdata++;
				l = ((unsigned int) k << 8) + j;
				r = (byte) ( ((k & 0x7C) >> 2) << 3 );
				g = (byte) ( (((k & 0x03) << 3) + ((j & 0xE0) >> 5)) << 3 );
				b = (byte) ( (j & 0x1F) << 3 );
				a = 255;
				break;
			case 24:
				b = *pdata++;
				g = *pdata++;
				r = *pdata++;
				a = 255;
				l = 0;
				break;
			case 32:
				b = *pdata++;
				g = *pdata++;
				r = *pdata++;
				a = *pdata++;
				l = 0;
				break;
			default:
				if (isColorMapped)
					free (ColorMap);
				free (pic);
				*pic = NULL;
				FS_FreeFile (data);
			//	VID_Error ( ERR_DROP, "Illegal pixel_size '%d' in file '%s'\n", pixel_size, filename );
				VID_Printf (PRINT_ALL, "R_LoadTGA (%s): Illegal pixel_size '%d'\n", filename, pixel_size );
				return;
		 }

PixEncode:
		 if ( isColorMapped )
		 {
			 map_idx = l * 4;
			 *dst++ = ColorMap[map_idx + 0];
			 *dst++ = ColorMap[map_idx + 1];
			 *dst++ = ColorMap[map_idx + 2];
			 *dst++ = ColorMap[map_idx + 3];
		 }
		 else
		 {
			 *dst++ = r;
			 *dst++ = g;
			 *dst++ = b;
			 *dst++ = a;
		 }
	  }

	  if (interleave == TGA_IL_Four)
		  truerow += 4;
	  else if (interleave == TGA_IL_Two)
		  truerow += 2;
	  else
		  truerow++;

	  if (truerow >= h)
		  truerow = ++baserow;
	}

	if (isColorMapped)
		free (ColorMap);
   
	FS_FreeFile (data);
}

#else

/*
=============
R_LoadTGA
=============
*/
void R_LoadTGA (const char *name, byte **pic, int *width, int *height)
{
	int		columns, rows, numPixels;
	byte	*pixbuf;
	int		row, column;
	byte	*buf_p;
	byte	*buffer;
	int		length;
	TargaHeader		targa_header;
	byte			*targa_rgba;
	byte tmp[2];

	*pic = NULL;

	//
	// load the file
	//
	length = FS_LoadFile (name, (void **)&buffer);
	if (!buffer)
	{	// Knightmare- skip this unless developer >= 2 because it spams the console
		if (developer->integer > 1)
			VID_Printf (PRINT_DEVELOPER, "Bad tga file %s\n", name);
		return;
	}

	buf_p = buffer;

	targa_header.id_length = *buf_p++;
	targa_header.colormap_type = *buf_p++;
	targa_header.image_type = *buf_p++;
	
	tmp[0] = buf_p[0];
	tmp[1] = buf_p[1];
	targa_header.colormap_index = LittleShort ( *((short *)tmp) );
	buf_p+=2;
	tmp[0] = buf_p[0];
	tmp[1] = buf_p[1];
	targa_header.colormap_length = LittleShort ( *((short *)tmp) );
	buf_p+=2;
	targa_header.colormap_size = *buf_p++;
	targa_header.x_origin = LittleShort ( *((short *)buf_p) );
	buf_p+=2;
	targa_header.y_origin = LittleShort ( *((short *)buf_p) );
	buf_p+=2;
	targa_header.width = LittleShort ( *((short *)buf_p) );
	buf_p+=2;
	targa_header.height = LittleShort ( *((short *)buf_p) );
	buf_p+=2;
	targa_header.pixel_size = *buf_p++;
	targa_header.attributes = *buf_p++;

	// Knightmare- check for bad data
	if (!targa_header.width || !targa_header.height) {
		VID_Printf (PRINT_ALL, "Bad tga file %s\n", name);
		FS_FreeFile (buffer);
		return;
	}

	if (targa_header.image_type != 2 
		&& targa_header.image_type != 10) {
	//	VID_Error (ERR_DROP, "R_LoadTGA: Only type 2 and 10 targa RGB images supported\n");
		VID_Printf (PRINT_ALL, "R_LoadTGA: %s has wrong image format; only type 2 and 10 targa RGB images supported.\n", name);
		FS_FreeFile (buffer);
		return;
	}

	if (targa_header.colormap_type !=0 
		|| (targa_header.pixel_size!=32 && targa_header.pixel_size!=24)) {
	//	VID_Error (ERR_DROP, "R_LoadTGA: Only 32 or 24 bit images supported (no colormaps)\n");
		VID_Printf (PRINT_ALL, "R_LoadTGA: %s has wrong image format; only 32 or 24 bit images supported (no colormaps).\n", name);
		FS_FreeFile (buffer);
		return;
	}

	columns = targa_header.width;
	rows = targa_header.height;
	numPixels = columns * rows;

	if (width)
		*width = columns;
	if (height)
		*height = rows;

	targa_rgba = malloc (numPixels*4);
	*pic = targa_rgba;

	if (targa_header.id_length != 0)
		buf_p += targa_header.id_length;  // skip TARGA image comment
	
	if (targa_header.image_type==2) {  // Uncompressed, RGB images
		for(row=rows-1; row>=0; row--) {
			pixbuf = targa_rgba + row*columns*4;
			for(column=0; column<columns; column++) {
				unsigned char red,green,blue,alphabyte;
				switch (targa_header.pixel_size) {
					case 24:
							
							blue = *buf_p++;
							green = *buf_p++;
							red = *buf_p++;
							*pixbuf++ = red;
							*pixbuf++ = green;
							*pixbuf++ = blue;
							*pixbuf++ = 255;
							break;
					case 32:
							blue = *buf_p++;
							green = *buf_p++;
							red = *buf_p++;
							alphabyte = *buf_p++;
							*pixbuf++ = red;
							*pixbuf++ = green;
							*pixbuf++ = blue;
							*pixbuf++ = alphabyte;
							break;
				}
			}
		}
	}
	else if (targa_header.image_type==10) {   // Runlength encoded RGB images
		unsigned char red,green,blue,alphabyte,packetHeader,packetSize,j;
		for(row=rows-1; row>=0; row--) {
			pixbuf = targa_rgba + row*columns*4;
			for(column=0; column<columns; ) {
				packetHeader= *buf_p++;
				packetSize = 1 + (packetHeader & 0x7f);
				if (packetHeader & 0x80) {        // run-length packet
					switch (targa_header.pixel_size) {
						case 24:
								blue = *buf_p++;
								green = *buf_p++;
								red = *buf_p++;
								alphabyte = 255;
								break;
						case 32:
								blue = *buf_p++;
								green = *buf_p++;
								red = *buf_p++;
								alphabyte = *buf_p++;
								break;
					}
	
					for(j = 0; j < packetSize; j++) {
						*pixbuf++=red;
						*pixbuf++=green;
						*pixbuf++=blue;
						*pixbuf++=alphabyte;
						column++;
						if (column==columns) { // run spans across rows
							column=0;
							if (row>0)
								row--;
							else
								goto breakOut;
							pixbuf = targa_rgba + row*columns*4;
						}
					}
				}
				else {                            // non run-length packet
					for(j = 0; j < packetSize; j++) {
						switch (targa_header.pixel_size) {
							case 24:
									blue = *buf_p++;
									green = *buf_p++;
									red = *buf_p++;
									*pixbuf++ = red;
									*pixbuf++ = green;
									*pixbuf++ = blue;
									*pixbuf++ = 255;
									break;
							case 32:
									blue = *buf_p++;
									green = *buf_p++;
									red = *buf_p++;
									alphabyte = *buf_p++;
									*pixbuf++ = red;
									*pixbuf++ = green;
									*pixbuf++ = blue;
									*pixbuf++ = alphabyte;
									break;
						}
						column++;
						if (column==columns) { // pixel packet run spans across rows
							column=0;
							if (row>0)
								row--;
							else
								goto breakOut;
							pixbuf = targa_rgba + row*columns*4;
						}						
					}
				}
			}
			breakOut:;
		}
	}

	FS_FreeFile (buffer);
}

#endif


/*
==================
R_WriteTGA

Writes a raw image to a TGA file
==================
*/
void R_WriteTGA (byte *rawImage, int width, int height, int nBytes, const char *filename, qboolean isFlipped, qboolean relativePath, qboolean checkIfExists)
{
	int		i, temp, nBits;
	size_t	imageSize, lineSize, srcPos, bufPos, c;
	char	checkname[MAX_OSPATH];
	byte	*buffer;
	FILE	*file = NULL;
	
	if ( !rawImage || !filename || (width <= 0) || (height <= 0) || (nBytes < 3) || (nBytes > 4) ) {
	//	VID_Printf (PRINT_ALL, "R_WriteTGA: bad parms\n");
		return;
	}
	
	imageSize = width * height * nBytes;
	lineSize = width * nBytes;
	nBits = (nBytes == 4) ? 32 : 24;

	if (relativePath)
		Com_sprintf (checkname, sizeof(checkname), "%s/%s", FS_Savegamedir(), filename);
	else
		Q_strncpyz (checkname, sizeof(checkname), filename);
	FS_CreatePath (checkname);
	if (checkIfExists) {
		file = fopen (checkname, "rb");
	}
	if ( !file )
	{
		buffer = malloc(imageSize + 18);
		memset (buffer, 0, 18);
		buffer[2] = 2;		// uncompressed type
		buffer[12] = width & 255;
		buffer[13] = width >> 8;
		buffer[14] = height & 255;
		buffer[15] = height >> 8;
		buffer[16] = nBits;	// pixel size
		if (isFlipped) {
			// default is upside-down image
			memcpy (buffer+18, rawImage, imageSize);
		}
		else {
			for (srcPos = (imageSize - lineSize), bufPos = 18; srcPos >= 0, bufPos < (imageSize + 18); srcPos -= lineSize, bufPos += lineSize) {
				memcpy (buffer + bufPos, rawImage + srcPos, lineSize);
			}
		}

		// swap rgb to bgr
		c = imageSize + 18;
		for (i = 18; i < c; i += nBytes)
		{
			temp = buffer[i];
			buffer[i] = buffer[i+2];
			buffer[i+2] = temp;
		}

		file = fopen (checkname, "wb");
		if (file != NULL) {
			fwrite (buffer, 1, c, file);
			fclose (file);
		}
		else
			VID_Printf (PRINT_ALL, "R_WriteTGA: couldn't open %s for writing\n", checkname);

		free (buffer);
	}
	else {
		fclose (file);
		VID_Printf (PRINT_ALL, "R_WriteTGA: %s already exists\n", checkname);
	}
}


/*
=================================================================

PNG LOADING

From Quake2Max

=================================================================
*/
#ifdef PNG_SUPPORT

// Knightmare- abstracted function call for png_set_gray_1_2_4_to_8()
#if defined (PNG_LIBPNG_VER) && (PNG_LIBPNG_VER < 10209)
#define PNG_GRAYFUNC_1_2_4_to_8(a)	png_set_gray_1_2_4_to_8(a)
#else
#define PNG_GRAYFUNC_1_2_4_to_8(a)	png_set_expand_gray_1_2_4_to_8(a)
#endif

typedef struct png_handle_s 
{
	char	*tmpBuf;
	int		tmpi;
	int /*long*/	fBgColor;		// DL Background color Added 30/05/2000
	int		fTransparent;	// DL Is this Image Transparent?   Added 30/05/2000
	int /*long*/	fRowBytes;		// DL Added 30/05/2000
	double	fGamma;			// DL Added 07/06/2000
	double	fScreenGamma;	// DL Added 07/06/2000
	char	*fRowPtrs;		// DL Changed for consistancy 30/05/2000  
	char	*data;			// property data: pByte read fData;
	char	*title;
	char	*author;
	char	*description;
	int		bitDepth;
	int		bytesPerPixel;
	int		colorType;
	int		height;
	int		width;
	int		interlace;
	int		compression;
	int		filter;
	double	lastModified;
	int		transparent;
} png_handle_t;

png_handle_t	*r_png_handle = NULL;

void R_InitializePNGData (void) 
{
	size_t /*long*/*cvaluep; //ub
	int /*long*/	y;

	// Initialize Data and RowPtrs
	if (r_png_handle->data) 
	{
		free (r_png_handle->data);
		r_png_handle->data = NULL;
	}
	if (r_png_handle->fRowPtrs) 
	{
		free (r_png_handle->fRowPtrs);
		r_png_handle->fRowPtrs = NULL;
	}
	r_png_handle->data = malloc(r_png_handle->height * r_png_handle->fRowBytes ); // DL Added 30/5/2000
	r_png_handle->fRowPtrs = malloc(sizeof(void*) * r_png_handle->height);

	if ( (r_png_handle->data) && (r_png_handle->fRowPtrs) ) 
	{
		cvaluep = (size_t /*long*/*)r_png_handle->fRowPtrs;    
		for (y=0; y < r_png_handle->height; y++)
		{
			cvaluep[y] = (size_t /*long*/)r_png_handle->data + ( y * (size_t /*long*/)r_png_handle->fRowBytes ); // DL Added 08/07/2000      
		}
	}
}

void R_CreatePNG (void) 
{
	if (r_png_handle)
		return;
	r_png_handle = malloc(sizeof(png_handle_t));
	r_png_handle->data    = NULL;
	r_png_handle->fRowPtrs = NULL;
	r_png_handle->height  = 0;
	r_png_handle->width   = 0;
	r_png_handle->colorType = PNG_COLOR_TYPE_RGBA;	// was PNG_COLOR_TYPE_RGB
	r_png_handle->interlace = PNG_INTERLACE_NONE;
	r_png_handle->compression = PNG_COMPRESSION_TYPE_DEFAULT;
	r_png_handle->filter = PNG_FILTER_TYPE_DEFAULT;
}

void R_DestroyPNG (qboolean keepData) 
{  
	if ( !r_png_handle ) 
		return;
	if (r_png_handle->data && !keepData) 
		free (r_png_handle->data);
	if (r_png_handle->fRowPtrs) 
		free (r_png_handle->fRowPtrs);
	free (r_png_handle);
	r_png_handle = NULL;
}

void PNGAPI R_ReadPNGData (png_structp png, png_bytep data, png_size_t length)	// called by libpng
{
	int	i;

	for (i = 0; i < length; i++) 
		data[i] = r_png_handle->tmpBuf[r_png_handle->tmpi++];    // give pnglib a some more bytes  
}

static char	r_pngColorTypeStr[16];
char *R_GetPNGColorTypeString (int headerColorType)
{
	if (headerColorType == PNG_COLOR_TYPE_GRAY)
		Com_sprintf (r_pngColorTypeStr, sizeof(r_pngColorTypeStr), "GRAY");
	else if (headerColorType == PNG_COLOR_TYPE_PALETTE)
		Com_sprintf (r_pngColorTypeStr, sizeof(r_pngColorTypeStr), "PALETTE");
	else if (headerColorType == PNG_COLOR_TYPE_RGB)
		Com_sprintf (r_pngColorTypeStr, sizeof(r_pngColorTypeStr), "RGB");
	else if (headerColorType == PNG_COLOR_TYPE_RGB_ALPHA)
		Com_sprintf (r_pngColorTypeStr, sizeof(r_pngColorTypeStr), "RGB_ALPHA");
	else if (headerColorType == PNG_COLOR_TYPE_GRAY_ALPHA)
		Com_sprintf (r_pngColorTypeStr, sizeof(r_pngColorTypeStr), "GRAY_ALPHA");
	else
		Com_sprintf (r_pngColorTypeStr, sizeof(r_pngColorTypeStr), "unknown");

	return &r_pngColorTypeStr[0];
}


/*
==============
R_LoadPNG

Returns true if image has an alpha channel
==============
*/
qboolean R_LoadPNG (const char *filename, byte **pic, int *width, int *height)
{
	png_structp	png;
	png_infop	pnginfo;
	byte		ioBuffer[8192];
	int			len, colorType = 0;
	byte		*raw;

	*pic = NULL;

	if ( !filename || (filename[0] == '\0') )
		return false;

	len = FS_LoadFile (filename, (void **)&raw);

	if (!raw)
	{	// Knightmare- skip this unless developer >= 2 because it spams the console
		if (developer->integer > 1)
			VID_Printf (PRINT_DEVELOPER, "R_LoadPNG (%s): Bad png file\n", filename);
		return false;
	}

	if ( png_sig_cmp(raw, 0, 4) ) {
		FS_FreeFile ((void *)raw);
		return false;
	}

	png = png_create_read_struct (PNG_LIBPNG_VER_STRING, 0, 0, 0);
	if (!png) { 
		FS_FreeFile ((void *)raw);
		return false;
	}

	pnginfo = png_create_info_struct (png);

	if (!pnginfo) {
		png_destroy_read_struct (&png, &pnginfo, 0);
		FS_FreeFile ((void *)raw);
		return false;
	}

	png_set_sig_bytes (png, 0 /*sizeof( sig )*/ );

	R_CreatePNG ();				// creates the r_png_handle struct

	r_png_handle->tmpBuf = raw;	// buf = whole file content
	r_png_handle->tmpi = 0; 
	png_set_read_fn (png, ioBuffer, R_ReadPNGData);
	png_read_info (png, pnginfo);

	png_get_IHDR (png, pnginfo, &r_png_handle->width, &r_png_handle->height, &r_png_handle->bitDepth,
				&r_png_handle->colorType, &r_png_handle->interlace, &r_png_handle->compression, &r_png_handle->filter);
	colorType = r_png_handle->colorType;
	// ...removed bgColor code here...

	// conversion of non-RGB types to RGBA is not working, so exclude them for now
/*	if ( (r_png_handle->colorType != PNG_COLOR_TYPE_RGB) && (r_png_handle->colorType != PNG_COLOR_TYPE_RGB_ALPHA) ) {
		VID_Printf (PRINT_DEVELOPER, "R_LoadPNG (%s): png type is non-RGB, non-RGBA, aborting load\n", filename);
		png_destroy_read_struct (&png, &pnginfo, 0);
		R_DestroyPNG (false);
		FS_FreeFile ((void *)raw);
		return false;
	} */

/*	VID_Printf (PRINT_DEVELOPER, "(%s): loaded PNG header, bitDepth = %i, colorType = %s\n",
				filename, r_png_handle->bitDepth, R_GetPNGColorTypeString(r_png_handle->colorType)); */

	// Convert paletted to RGB
	if (r_png_handle->colorType == PNG_COLOR_TYPE_PALETTE) {
	//	VID_Printf (PRINT_DEVELOPER, "(%s): converting paletted to RGB\n", filename);
		png_set_palette_to_rgb (png);
	}

	// Expand 1/2/4-bit grayscale to 8-bit
	if ( (r_png_handle->colorType == PNG_COLOR_TYPE_GRAY) && (r_png_handle->bitDepth < 8) ) {
	//	VID_Printf (PRINT_DEVELOPER, "(%s): expanding 1/2/4-bit grayscale to 8-bit\n", filename);
		PNG_GRAYFUNC_1_2_4_to_8 (png);
	}

	// Expand grayscale to RGB
	if ( (r_png_handle->colorType == PNG_COLOR_TYPE_GRAY) || (r_png_handle->colorType == PNG_COLOR_TYPE_GRAY_ALPHA) ) {
	//	VID_Printf (PRINT_DEVELOPER, "(%s): converting grayscale to RGB\n", filename);
		png_set_gray_to_rgb (png);
	}

	// Enable pixel packing for sub 8-bit image
	if (r_png_handle->bitDepth < 8) {
	//	VID_Printf (PRINT_DEVELOPER, "(%s): enabling pixel packing for sub 8-bit\n", filename);
		png_set_packing (png);
	//	png_set_expand (png);
	}
	// Chop 16-bit image to 8-bit
	else if (r_png_handle->bitDepth == 16) {
	//	VID_Printf (PRINT_DEVELOPER, "(%s): chopping 16-bit to 8-bit\n", filename);
		png_set_strip_16 (png);
	}

	// Add alpha channel if present
	if ( png_get_valid(png, pnginfo, PNG_INFO_tRNS) ) {
	//	VID_Printf (PRINT_DEVELOPER, "(%s): adding alpha channel\n", filename);
		png_set_tRNS_to_alpha (png);
	}

	// Expand to 32-bit if no alpha channel
	if ( (r_png_handle->colorType != PNG_COLOR_TYPE_RGB_ALPHA) && (r_png_handle->colorType != PNG_COLOR_TYPE_GRAY_ALPHA) ) {
	//	VID_Printf (PRINT_DEVELOPER, "(%s): expanding to 32-bit\n", filename);
		png_set_filler (png, 255, PNG_FILLER_AFTER);
	}

	// update the info structure
	png_read_update_info (png, pnginfo);

	r_png_handle->fRowBytes = (int)png_get_rowbytes (png, pnginfo);
	r_png_handle->bytesPerPixel = png_get_channels (png, pnginfo);  // DL Added 30/08/2000

	R_InitializePNGData ();
	if ( (r_png_handle->data) && (r_png_handle->fRowPtrs) )
		png_read_image (png, (png_bytepp)r_png_handle->fRowPtrs);

	png_read_end (png, pnginfo); // read last information chunks

	png_destroy_read_struct (&png, &pnginfo, 0);

	// only load 32 bit by now...
	if (r_png_handle->bitDepth == 8) {
		*pic = r_png_handle->data;
		if (width)
			*width = r_png_handle->width;
		if (height)
			*height = r_png_handle->height;
	}
	else {
		VID_Printf (PRINT_DEVELOPER, "R_LoadPNG (%s): Bad png color depth\n", filename);
		*pic = NULL;
		free (r_png_handle->data);
	}

	R_DestroyPNG (true);
	FS_FreeFile ((void *)raw);

	return (colorType == PNG_COLOR_TYPE_RGB_ALPHA) || (colorType == PNG_COLOR_TYPE_GRAY_ALPHA);
}


/*
==================
R_WritePNG

Writes a raw image to a PNG file
==================
*/
void R_WritePNG (byte *rawImage, int width, int height, int nBytes, const char *filename, qboolean isFlipped, qboolean relativePath, qboolean checkIfExists)
{
	int			i, colorType;
	size_t		imageSize;
	char		checkname[MAX_OSPATH];
	FILE		*file = NULL;
	png_structp	png_sptr;
	png_infop	png_infoptr;
	void		*lineptr;

	if ( !rawImage || !filename || (width <= 0) || (height <= 0) || (nBytes < 3) || (nBytes > 4) ) {
	//	VID_Printf (PRINT_ALL, "R_WritePNG: bad parms\n");
		return;
	}
	
	imageSize = width * height * nBytes;

	if (relativePath)
		Com_sprintf (checkname, sizeof(checkname), "%s/%s", FS_Savegamedir(), filename);
	else
		Q_strncpyz (checkname, sizeof(checkname), filename);
	FS_CreatePath (checkname);
	if (checkIfExists) {
		file = fopen (checkname, "rb");
	}
	if ( !file )
	{
		png_sptr = png_create_write_struct (PNG_LIBPNG_VER_STRING, 0, 0, 0);
		if ( !png_sptr ) {
			VID_Printf (PRINT_ALL, "R_WritePNG: Couldn't create PNG struct\n"); 
			return;
		}

		png_infoptr = png_create_info_struct (png_sptr);
		if ( !png_infoptr ) {
			png_destroy_write_struct (&png_sptr, 0);
			VID_Printf (PRINT_ALL, "R_WritePNG: Couldn't create info struct\n"); 
			return;
		}

		if ( setjmp(png_jmpbuf(png_sptr)) ) {
			png_destroy_info_struct (png_sptr, &png_infoptr);
			png_destroy_write_struct (&png_sptr, 0);
			VID_Printf (PRINT_ALL, "R_WritePNG: bad data\n"); 
			return;
		}

		// open png file
		file = fopen(checkname, "wb");
		if ( !file ) {
			png_destroy_info_struct (png_sptr, &png_infoptr);
			png_destroy_write_struct (&png_sptr, 0);
			VID_Printf (PRINT_ALL, "R_WritePNG: Couldn't open %s for writing\n", checkname); 
			return;
 		}

		// encode and output
		colorType = (nBytes == 4) ? PNG_COLOR_TYPE_RGB_ALPHA : PNG_COLOR_TYPE_RGB;
		png_init_io (png_sptr, file);
		png_set_IHDR (png_sptr, png_infoptr, width, height, 8, colorType,
					PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_BASE, PNG_FILTER_TYPE_BASE);
		png_write_info (png_sptr, png_infoptr);
		if (isFlipped) {
			for (i = (height-1); i >= 0; i--) {
				lineptr = rawImage + i * width * nBytes;
				png_write_row (png_sptr, lineptr);
			}
		}
		else {
			for (i = 0; i < height; i++) {
				lineptr = rawImage + i * width * nBytes;
				png_write_row (png_sptr, lineptr);
			}
		}
		png_write_end (png_sptr, png_infoptr);

		// clean up
		fclose (file);
		png_destroy_info_struct (png_sptr, &png_infoptr);
		png_destroy_write_struct (&png_sptr, 0);

		// close File
		fclose (file);
	}
	else {
		fclose (file);
		VID_Printf (PRINT_ALL, "R_WritePNG: %s already exists\n", checkname);
	}
}
#endif	// PNG_SUPPORT

/*
=================================================================

JPEG LOADING

By Robert 'Heffo' Heffernan

=================================================================
*/

void jpg_null (j_decompress_ptr cinfo)
{
}

unsigned char jpg_fill_input_buffer (j_decompress_ptr cinfo)
{
    VID_Printf (PRINT_ALL, "Premature end of JPEG data\n");
    return 1;
}

void jpg_skip_input_data (j_decompress_ptr cinfo, long num_bytes)
{
    cinfo->src->next_input_byte += (size_t) num_bytes;
    cinfo->src->bytes_in_buffer -= (size_t) num_bytes;

    if (cinfo->src->bytes_in_buffer < 0) 
		VID_Printf (PRINT_ALL, "Premature end of JPEG data\n");
}

//void jpeg_mem_src (j_decompress_ptr cinfo, const byte *mem, unsigned long len)
void jpeg_mem_src (j_decompress_ptr cinfo, const byte *mem, size_t len)
{
    cinfo->src = (struct jpeg_source_mgr *)(*cinfo->mem->alloc_small)((j_common_ptr) cinfo, JPOOL_PERMANENT, sizeof(struct jpeg_source_mgr));
    cinfo->src->init_source = jpg_null;
    cinfo->src->fill_input_buffer = jpg_fill_input_buffer;
    cinfo->src->skip_input_data = jpg_skip_input_data;
    cinfo->src->resync_to_restart = jpeg_resync_to_restart;
    cinfo->src->term_source = jpg_null;
    cinfo->src->bytes_in_buffer = len;
    cinfo->src->next_input_byte = mem;
}

#define DSTATE_START	200	/* after create_decompress */
#define DSTATE_INHEADER	201	/* reading header markers, no SOS yet */

/*
==============
R_LoadJPG
==============
*/
void R_LoadJPG (const char *filename, byte **pic, int *width, int *height)
{
	struct jpeg_decompress_struct	cinfo;
	struct jpeg_error_mgr			jerr;
	byte							*rawdata, *rgbadata, *scanline, *p, *q;
	int								rawsize, i;

	if ( !filename || (filename[0] == '\0') )
		return;

	// Load JPEG file into memory
	rawsize = FS_LoadFile(filename, (void **)&rawdata);
	if (!rawdata)
	{	// Knightmare- skip this unless developer >= 2 because it spams the console
		if (developer->integer > 1)
			VID_Printf (PRINT_DEVELOPER, "R_LoadJPG (%s): Bad jpg file\n", filename);
		return;	
	}

	// Knightmare- check for bad data
	if (	rawdata[6] != 'J'
		||	rawdata[7] != 'F'
		||	rawdata[8] != 'I'
		||	rawdata[9] != 'F' ) {
		VID_Printf (PRINT_ALL, "R_LoadJPG (%s): Bad jpg file\n", filename);
		FS_FreeFile(rawdata);
		return;
	}

	// Initialise libJpeg Object
	cinfo.err = jpeg_std_error(&jerr);
	jpeg_create_decompress (&cinfo);

	// Feed JPEG memory into the libJpeg Object
	jpeg_mem_src (&cinfo, rawdata, rawsize);

	// Process JPEG header
	jpeg_read_header (&cinfo, true);

	// Start Decompression
	jpeg_start_decompress (&cinfo);

	// Check Color Components
	if (cinfo.output_components != 3)
	{
		VID_Printf (PRINT_ALL, "R_LoadJPG (%s): Invalid JPEG color components\n", filename);
		jpeg_destroy_decompress (&cinfo);
		FS_FreeFile (rawdata);
		return;
	}

	// Allocate Memory for decompressed image
	rgbadata = malloc(cinfo.output_width * cinfo.output_height * 4);
	if (!rgbadata)
	{
		VID_Printf (PRINT_ALL, "R_LoadJPG (%s): Insufficient RAM for JPEG buffer\n", filename);
		jpeg_destroy_decompress (&cinfo);
		FS_FreeFile (rawdata);
		return;
	}

	// Pass sizes to output
	if (width)
		*width = cinfo.output_width;
	if (height)
		*height = cinfo.output_height;

	// Allocate Scanline buffer
	scanline = malloc(cinfo.output_width * 3);
	if (!scanline)
	{
		VID_Printf (PRINT_ALL, "R_LoadJPG (%s): Insufficient RAM for JPEG scanline buffer\n", filename);
		free (rgbadata);
		jpeg_destroy_decompress (&cinfo);
		FS_FreeFile (rawdata);
		return;
	}

	// Read Scanlines, and expand from RGB to RGBA
	q = rgbadata;
	while (cinfo.output_scanline < cinfo.output_height)
	{
		p = scanline;
		jpeg_read_scanlines (&cinfo, &scanline, 1);

		for (i = 0; i < cinfo.output_width; i++)
		{
			q[0] = p[0];
			q[1] = p[1];
			q[2] = p[2];
			q[3] = 255;

			p+=3; q+=4;
		}
	}

	// Free the scanline buffer
	free (scanline);

	// Finish Decompression
	jpeg_finish_decompress (&cinfo);

	// Destroy JPEG object
	jpeg_destroy_decompress (&cinfo);

	// Free raw data buffer
	FS_FreeFile (rawdata);

	// Return the 'rgbadata'
	*pic = rgbadata;
}


/*
==================
R_WriteJPG

Writes a raw image to a JPG file
Based on code by Robert 'Heffo' Heffernan
==================
*/
void R_WriteJPG (byte *rawImage, int width, int height, int nBytes, const char *filename, int quality, qboolean relativePath, qboolean checkIfExists)
{
	size_t						imageSize;
	char						checkname[MAX_OSPATH];
	FILE						*file = NULL;
	int							offset;
	struct jpeg_compress_struct	cinfo;
	struct jpeg_error_mgr		jerr;
	JSAMPROW					s[1];
	
	if ( !rawImage || !filename || (width <= 0) || (height <= 0) || (nBytes < 3) || (nBytes > 3) ) {
	//	VID_Printf (PRINT_ALL, "R_WriteJPG: bad parms\n");
		return;
	}
	
	imageSize = width * height * nBytes;

	if (relativePath)
		Com_sprintf (checkname, sizeof(checkname), "%s/%s", FS_Savegamedir(), filename);
	else
		Q_strncpyz (checkname, sizeof(checkname), filename);
	FS_CreatePath (checkname);
	if (checkIfExists) {
		file = fopen (checkname, "rb");
	}
	if ( !file )
	{
		file = fopen (checkname, "wb");
		if ( !file ) {
			VID_Printf (PRINT_ALL, "R_WriteJPG: couldn't open %s for writing\n", checkname);
			return;
		}

		// Initialise the JPEG compression object
		cinfo.err = jpeg_std_error (&jerr);
		jpeg_create_compress (&cinfo);
		jpeg_stdio_dest (&cinfo, file);

		// Setup JPEG Parameters
		cinfo.image_width = width;
		cinfo.image_height = height;
		cinfo.in_color_space = JCS_RGB;
		cinfo.input_components = 3;
		jpeg_set_defaults (&cinfo);
		jpeg_set_quality (&cinfo, quality, TRUE);

		// Start Compression
		jpeg_start_compress (&cinfo, true);

		// Feed Scanline data
		offset = (cinfo.image_width * cinfo.image_height * 3) - (cinfo.image_width * 3);
		while (cinfo.next_scanline < cinfo.image_height) {
			s[0] = &rawImage[offset - (cinfo.next_scanline * (cinfo.image_width * 3))];
			jpeg_write_scanlines (&cinfo, s, 1);
		}

		// Finish Compression
		jpeg_finish_compress (&cinfo);

		// Destroy JPEG object
		jpeg_destroy_compress (&cinfo);

		// Close File
		fclose (file);
	}
	else {
		fclose (file);
		VID_Printf (PRINT_ALL, "R_WriteJPG: %s already exists\n", checkname);
	}
}
