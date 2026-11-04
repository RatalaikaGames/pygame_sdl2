#include <algorithm>
#include <stdint.h>
#include <stdio.h>
#include <assert.h>

static void error(const char* message)
{
	fprintf(stderr, message);
	assert(0);
	exit(-1);
}

//required for compiling some extern "C" -> SDL -> system math headers
#include <math.h>

extern "C"
{
	#include "surface.h"
}

static void clipRectangle(int w, int h, SDL_Rect* r)
{
	//not 100% sure this is right

	if(r->x < 0)
	{
		r->w += r->x;
		r->x = 0;
	}
	if(r->y < 0)
	{
		r->h += r->y;
		r->y = 0;
	}

	int right = r->x + r->w;
	int bottom = r->y + r->h;

	if(right > w)
		r->w -= (right-w);
	if(bottom > h)
		r->h -= (bottom-h);

	if(r->w < 0) r->w = 0;
	if(r->h < 0) r->h = 0;
}

template<bool SRCA, bool SRCB>
static void pygame_Blit_blend_std(uint8_t* srcp, uint8_t* dstp, int todow, int todoh, int srcpitch, int dstpitch)
{
	#define UNPACK \
		uint8_t &src_r = srcp[0]; uint8_t &src_g = srcp[1]; uint8_t &src_b = srcp[2]; uint8_t &src_a = srcp[3]; \
		uint8_t &dst_r = dstp[0]; uint8_t &dst_g = dstp[1]; uint8_t &dst_b = dstp[2]; uint8_t &dst_a = dstp[3];

	for(int y=0;y<todoh;y++)
	{
		if(!SRCA && !SRCB)
		{
			//fast path
			memcpy(dstp,srcp,todow*4);
			srcp += srcpitch;
			dstp += dstpitch;
		}
		for(int x=0;x<todow;x++)
		{
			UNPACK;
			if(!SRCA)
				src_a = 0xFF;
			if(!SRCB)
				dst_a = 0xFF;
			//have to copy formula from GPL code to preserve semantics
			dst_r = (((src_r - dst_r) * src_a) >> 8) + dst_r;
			dst_g = (((src_g - dst_g) * src_a) >> 8) + dst_g;
			dst_b = (((src_b - dst_b) * src_a) >> 8) + dst_b;
			dst_a = src_a + dst_a - ((src_a * dst_a) / 255);
			srcp += 4;
			dstp += 4;
		}
		srcp += srcpitch - todow*4;
		dstp += dstpitch - todow*4;
	}
}

//return -1 for errors
//assume the "dst" has pixel alpha
extern "C" int pygame_Blit(SDL_Surface * src, SDL_Rect * srcrect, SDL_Surface * dst, SDL_Rect * dstrect, int the_args)
{
	//not 100% sure this is right

	SDL_Rect srcr, dstr;

	//get the basic work rectangles
	//1. src
	if(srcrect) srcr = *srcrect;
	else 
	{
		srcr.x = srcr.y = 0;
		srcr.w = src->w;
		srcr.h = src->h;
	}

	//2. dst
	if(dstrect) dstr = *dstrect;
	else 
	{
		dstr.x = dstr.y = 0;
		dstr.w = dst->w;
		dstr.h = dst->h;
	}

	//actually, the destination rect's dimensions are supposed to be ignored (a rect is used to pass in an offset only)
	//to keep things simple, let's assume it's effectively infinite (it will be clipped to the clip rectangle momentarily)
	//I chose these values so in case a width gets padded out during further processing, it won't be near to overflowing the positive integers
	dstr.w = 0x40000000;
	dstr.h = 0x40000000;

	//clip the destination rect against the clip rect
	//NOTE: this will be insufficient in case the clip rect x/y is non-zero, since this clip function doesn't take an x and y
	//I will handle that only once I have a test case. 
	assert(dst->clip_rect.x == 0);
	assert(dst->clip_rect.y == 0);
	clipRectangle(dst->clip_rect.w, dst->clip_rect.h, &dstr);

	//clip the rects against the physical surface
	clipRectangle(src->w, src->h, &srcr);
	clipRectangle(dst->w, dst->h, &dstr);

	int todow = std::min(srcr.w,dstr.w);
	int todoh = std::min(srcr.h,dstr.h);

	if(todow == 0 || todoh == 0)
		return 0;

	SDL_LockSurface(src);
	SDL_LockSurface(dst);

	uint8_t* srcp = (uint8_t*)src->pixels;
	uint8_t* dstp = (uint8_t*)dst->pixels;
	srcp += src->pitch * srcr.y + srcr.x * src->format->BytesPerPixel;
	dstp += dst->pitch * dstr.y + dstr.x * dst->format->BytesPerPixel;

	if(src->format->BitsPerPixel != 32) error("Unexpected src bpp on pygs blit");
	if(dst->format->BitsPerPixel != 32) error("Unexpected dst bpp on pygs blit");

	if(src->format->Amask == 0xFF000000 || src->format->Amask == 0x00000000) {}
	else error("Unexpected src AMask on pygs blit");

	if(dst->format->Amask == 0xFF000000 || dst->format->Amask == 0x00000000) {}
	else error("Unexpected dst AMask on pygs blit");

	switch(the_args)
	{
		case 0:
			//simple alpha blit
			//not 100% sure how to handle all the cases
			if(src->format->Amask == 0xFF000000)
			{
				if(dst->format->Amask == 0xFF000000)
					pygame_Blit_blend_std<true,true>(srcp,dstp,todow,todoh,src->pitch,dst->pitch);
				else
					pygame_Blit_blend_std<true,false>(srcp,dstp,todow,todoh,src->pitch,dst->pitch);
			}
			else
			{
				if(dst->format->Amask == 0xFF000000)
					pygame_Blit_blend_std<false,true>(srcp,dstp,todow,todoh,src->pitch,dst->pitch);
				else
					pygame_Blit_blend_std<false,false>(srcp,dstp,todow,todoh,src->pitch,dst->pitch);
			}
			break;
			

		default:
			error("Unexpected blend arg on pygs blit");
	}

	return 0;
}
