/*
 * VUEngine Core
 *
 * © Jorge Eremiev <jorgech3@gmail.com> and Christian Radke <c.radke@posteo.de>
 *
 * For the full copyright and license information, please view the LICENSE file
 * that was distributed with this source code.
 */

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// INCLUDES
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

#include <BgmapTexture.h>
#include <Mem.h>
#include <ParamTableManager.h>
#include <Printer.h>
#include <Singleton.h>
#include <Sprite.h>
#include <VirtualList.h>
#include <DisplayUnit.h>

#include "BgmapTextureManager.h"

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' DECLARATIONS
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

friend class TileSet;
friend class Texture;
friend class BgmapTexture;
friend class VirtualList;
friend class VirtualNode;

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' PUBLIC STATIC METHODS
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void BgmapTextureManager::print(int32 x __attribute__((unused)), int32 y __attribute__((unused)))
{
#ifndef __SHIPPING
	BgmapTextureManager bgmapTextureManager = BgmapTextureManager::getInstance();

	Printer::text("BGMAP TEXTURES USAGE", x, y++, NULL);
	Printer::text("Segments for textures: ", x, ++y, NULL);
	Printer::int32(BgmapTextureManager::getAvailableBgmapSegmentsForTextures(bgmapTextureManager), x + 23, y, NULL);
	Printer::text("Textures count: ", x, ++y, NULL);
	Printer::int32(VirtualList::getCount(bgmapTextureManager->textures), x + 23, y, NULL);

	y++;
	y++;
	Printer::text("Recyclable textures", x, y++, NULL);
	y++;
	Printer::text("Total: ", x, y++, NULL);
	Printer::text("Free: ", x, y++, NULL);

	y++;
	Printer::text("ROM", x, y++, NULL);
	y++;
	Printer::text("Address   Refs", x, y++, NULL);
	Printer::text("\x08\x08\x08\x08\x08\x08\x08\x08\x08\x08\x08\x08\x08\x08", x, y++, NULL);

	int32 i = 0;
	int32 j = 0;
	int32 recyclableTextures = 0;
	int32 freeEntries = 0;

	// Try to find a texture with the same bgmap spec
	for(VirtualNode node = bgmapTextureManager->textures->head; NULL != node; node = node->next)
	{
		BgmapTexture bgmapTexture = BgmapTexture::safeCast(node->data);

		const TextureSpec* allocatedTextureSpec = Texture::getSpec(bgmapTexture);

		if(allocatedTextureSpec->recyclable)
		{
			recyclableTextures++;
			freeEntries += !BgmapTexture::getUsageCount(bgmapTexture)? 1 : 0;

			Printer::hex((int32)Texture::getSpec(bgmapTexture), x + j, y + i, 8, NULL);
			Printer::int32(BgmapTexture::getUsageCount(bgmapTexture), x + j + 9, y + i, NULL);

			if(++i + y > __SCREEN_HEIGHT / 8)
			{
				i = 0;
				j += 11;

				if(j + x > __SCREEN_WIDTH / 8)
				{
					i = 0;
					j = 0;
				}
			}
		}
	}

	Printer::int32(recyclableTextures, x + 7, y - 7, NULL);
	Printer::int32(freeEntries, x + 7, y - 6, NULL);
#endif
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' PUBLIC METHODS
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

ClassPointer BgmapTextureManager::getTextureClass()
{
	return typeofclass(BgmapTexture);
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

void BgmapTextureManager::clear()
{
	uint16* bgmapStartAddress = (uint16*)__BGMAP_SPACE_BASE_ADDRESS;
	uint16* paramTableEnd = (uint16*)ParamTableManager::getParamTableEnd(ParamTableManager::getInstance());

	CACHE_RESET;

	// Clear every bgmap segment
	for(; bgmapStartAddress < paramTableEnd; bgmapStartAddress++)
	{
		*bgmapStartAddress = 0;
	}
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

void BgmapTextureManager::reset()
{
	NM_ASSERT(__BGMAP_SPACE_BASE_ADDRESS < ParamTableManager::getParamTableEnd(ParamTableManager::getInstance()), "BgmapTextureManager::reset: bgmap address space is negative");

	VirtualList::deleteData(this->textures);

	// Clear each bgmap segment usage
	for(int32 i = 0; i < __MAX_NUMBER_OF_BGMAPS_SEGMENTS; i++)
	{
		this->usedTiles[i] = 0;

		// Clear the offsets
		for(int32 j = 0; j <__NUM_BGMAPS_PER_SEGMENT; j++)
		{
			this->xOffset[i][j] = 0;
			this->yOffset[i][j] = 0;
		}
	}

	for(int32 i = 0; i < __MAX_NUMBER_OF_BGMAPS_SEGMENTS * __NUM_BGMAPS_PER_SEGMENT; i++)
	{
		this->offset[i][kXOffset] = -1;
		this->offset[i][kYOffset] = -1;
		this->offset[i][kCols] = 0;
		this->offset[i][kRows] = 0;
	}
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

void BgmapTextureManager::load(const TextureSpec** textureSpecs)
{
	// Textures
	if(NULL != textureSpecs)
	{
		VirtualList sortedTextureSpecs = new VirtualList();
		VirtualList preloadedTextures = new VirtualList();

		for(int16 i = 0; NULL != textureSpecs[i]; i++)
		{
			if(NULL == textureSpecs[i]->tileSetSpec)
			{
				continue;
			}
			
			if
			(
				textureSpecs[i]->recyclable 
				|| 
				(
					textureSpecs[i]->tileSetSpec->shared
				)
			)
			{
				VirtualNode node = NULL;

				for(node = sortedTextureSpecs->head; NULL != node; node = node->next)
				{
					const TextureSpec* sortedTextureSpec = (const TextureSpec*)node->data;

					if(textureSpecs[i] == sortedTextureSpec)
					{
						break;
					}

					if(textureSpecs[i]->rows < sortedTextureSpec->rows)
					{
						continue;
					}

					// The list only reads the specs back as const
					VirtualList::insertBefore(sortedTextureSpecs, node, (void*)textureSpecs[i]);
					break;
				}

				if(NULL == node)
				{
					VirtualList::pushBack(sortedTextureSpecs, (void*)textureSpecs[i]);
				}
			}
		}

		// Must not release the texture just after loading them so
		// The recyclable ones are not recycled immediately
		for(VirtualNode node = sortedTextureSpecs->head; NULL != node; node = node->next)
		{
			const TextureSpec* textureSpec = (const TextureSpec*)node->data;

			BgmapTexture bgmapTexture = 
				BgmapTextureManager::getBgmapTexture(this, (const BgmapTextureSpec*)textureSpec, 0, false, __WORLD_1x1);

			NM_ASSERT(!isDeleted(bgmapTexture), "BgmapTextureManager::loadTextures: failed to load bgmapTexture");
			VirtualList::pushBack(preloadedTextures, bgmapTexture);
		}

		delete sortedTextureSpecs;

		for(VirtualNode node = VirtualList::begin(preloadedTextures); NULL != node; node = node->next)
		{
			BgmapTextureManager::release(this, Texture::safeCast(node->data));
		}

		delete preloadedTextures;
	}
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

Texture BgmapTextureManager::get(const TextureSpec* textureSpec)
{
	return Texture::safeCast(BgmapTextureManager::getBgmapTexture(this, (const BgmapTextureSpec*)textureSpec, 0, false, 0));
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

void BgmapTextureManager::release(Texture texture)
{
	BgmapTexture bgmapTexture = BgmapTexture::safeCast(texture);
	
	if(!isDeleted(bgmapTexture))
	{
		if(BgmapTexture::decreaseUsageCount(bgmapTexture))
		{
			const TextureSpec* textureSpec = Texture::getSpec(bgmapTexture);

			if(NULL == textureSpec || (!textureSpec->recyclable && !textureSpec->tileSetSpec->shared))
			{
				uint16 textureId = bgmapTexture->id;
				VirtualList::removeData(this->textures, bgmapTexture);
				delete bgmapTexture;

				NM_ASSERT(textureId < __MAX_NUMBER_OF_BGMAPS_SEGMENTS * __NUM_BGMAPS_PER_SEGMENT, "BgmapTextureManager::releaseTexture: wrong texture id");

				if(__MAX_NUMBER_OF_BGMAPS_SEGMENTS * __NUM_BGMAPS_PER_SEGMENT > textureId)
				{
					VirtualNode node = VirtualList::getNode(this->textures, textureId);

					for(; NULL != node; node = node->next)
					{
						BgmapTexture bgmapTexture = BgmapTexture::safeCast(node->data);

						if(!isDeleted(bgmapTexture))
						{
							this->offset[textureId][kXOffset] = this->offset[textureId + 1][kXOffset];
							this->offset[textureId][kYOffset] = this->offset[textureId + 1][kYOffset];
							this->offset[textureId][kCols] = this->offset[textureId + 1][kCols];
							this->offset[textureId][kRows] = this->offset[textureId + 1][kRows];

							bgmapTexture->id = textureId++;						
						}
					}
				}
			}
		}
	}
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

void BgmapTextureManager::clearBgmapSegment(int32 segment)
{
	Mem::clear((uint8*)__BGMAP_SEGMENT(segment), 64 * 64 * 2);
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

void BgmapTextureManager::configure(uint32 paramTableBase)
{
	this->availableBgmapSegmentsForTextures = (uint32)((paramTableBase - __BGMAP_SPACE_BASE_ADDRESS) / __BGMAP_SEGMENT_SIZE);

	if(this->availableBgmapSegmentsForTextures > __MAX_NUMBER_OF_BGMAPS_SEGMENTS)
	{
		this->availableBgmapSegmentsForTextures = __MAX_NUMBER_OF_BGMAPS_SEGMENTS;
	}
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

int8 BgmapTextureManager::getAvailableBgmapSegmentsForTextures()
{
	return this->availableBgmapSegmentsForTextures;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

BgmapTexture BgmapTextureManager::getBgmapTexture
(
	const BgmapTextureSpec* bgmapTextureSpec, int16 minimumSegment, bool mustLiveAtEvenSegment, uint32 scValue
)
{
	if(NULL == bgmapTextureSpec)
	{
		NM_ASSERT(false, "BgmapTextureManager::getTexture: NULL spec provided");
		return NULL;
	}

	BgmapTexture bgmapTexture = NULL;

	if(NULL == bgmapTextureSpec->tileSetSpec)
	{
		bgmapTexture = BgmapTextureManager::allocateTexture(this, bgmapTextureSpec, minimumSegment, mustLiveAtEvenSegment, scValue);
	}
	else
	{
		if(!bgmapTextureSpec->tileSetSpec->shared)
		{
			if(bgmapTextureSpec->recyclable)
			{
				bgmapTexture = BgmapTextureManager::findTexture(this, bgmapTextureSpec, true);
			}
			
			if(NULL != bgmapTexture)
			{
				BgmapTexture::increaseUsageCount(bgmapTexture);
			}
			else
			{
				// Load a new texture
				bgmapTexture = 
					BgmapTextureManager::allocateTexture(this, bgmapTextureSpec, minimumSegment, mustLiveAtEvenSegment, scValue);
			}
		}
		else
		{
			// First try to find an already created texture
			bgmapTexture = BgmapTextureManager::findTexture(this, bgmapTextureSpec, false);

			// If couldn't find the texture
			if(NULL != bgmapTexture)
			{
				BgmapTexture::increaseUsageCount(bgmapTexture);
			}
			else
			{
				// Load it
				bgmapTexture = 
					BgmapTextureManager::allocateTexture(this, bgmapTextureSpec, minimumSegment, mustLiveAtEvenSegment, scValue);
			}
		}
	}

	if(!isDeleted(bgmapTexture) && kTextureWritten != bgmapTexture->status)
	{
		BgmapTexture::prepare(bgmapTexture);
	}

	return bgmapTexture;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

int16 BgmapTextureManager::getXOffset(int32 id)
{
	return this->offset[id][kXOffset];
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

int16 BgmapTextureManager::getYOffset(int32 id)
{
	return this->offset[id][kYOffset];
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' PRIVATE METHODS
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

void BgmapTextureManager::constructor()
{
	// Always explicitly call the base's constructor 
	Base::constructor();

	BgmapTextureManager::configure(this, __BGMAP_SPACE_BASE_ADDRESS);

	BgmapTextureManager::reset(this);
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

void BgmapTextureManager::destructor()
{
	// Always explicitly call the base's destructor 
	Base::destructor();
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

BgmapTexture BgmapTextureManager::findTexture(const BgmapTextureSpec* bgmapTextureSpec, bool recyclableOnly)
{
	TextureSpec* textureSpec = (TextureSpec*)bgmapTextureSpec;
	BgmapTexture selectedBgmapTexture = NULL;

	// Try to find a texture with the same bgmap spec
	for(VirtualNode node = this->textures->head; NULL != node; node = node->next)
	{
		BgmapTexture allocatedBgmapTexture = BgmapTexture::safeCast(node->data);
		const TextureSpec* allocatedTextureSpec = allocatedBgmapTexture->textureSpec;

		if(!recyclableOnly && allocatedTextureSpec == textureSpec)
		{
			if
			(
				(
					NULL == allocatedBgmapTexture->tileSet 
					|| 
					allocatedTextureSpec->tileSetSpec->shared == bgmapTextureSpec->tileSetSpec->shared
				) 
				&&
				(
					allocatedTextureSpec->padding.cols == bgmapTextureSpec->padding.cols 
					&& 
					allocatedTextureSpec->padding.rows == bgmapTextureSpec->padding.rows
				)
			)
			{
				// Return if found
				return allocatedBgmapTexture;
			}
		}

		if(!textureSpec->recyclable)
		{
			continue;
		}

		if(allocatedTextureSpec->recyclable && 0 == allocatedBgmapTexture->usageCount)
		{
			uint16 id = allocatedBgmapTexture->id;
			uint16 cols = this->offset[id][kCols];
			uint16 rows = this->offset[id][kRows];

			uint32 effectiveCols = Texture::getTotalCols(textureSpec);
			uint32 effectiveRows = Texture::getTotalRows(textureSpec);

			if
			(
				effectiveCols > (cols >> 2) && effectiveCols <= cols 
				&& 
				(effectiveRows > (rows >> 2)) && effectiveRows <= rows
			)
			{
				if(effectiveCols == cols && effectiveRows == rows)
				{
					selectedBgmapTexture = allocatedBgmapTexture;
					break;
				}
				else if(NULL == selectedBgmapTexture)
				{
					selectedBgmapTexture = allocatedBgmapTexture;
				}
				else 
				{
					uint16 selectedBgmapTextureId = selectedBgmapTexture->id;
					uint16 selectedBgmapTextureCols = this->offset[selectedBgmapTextureId][kCols];
					uint16 selectedBgmapTextureRows = this->offset[selectedBgmapTextureId][kRows];
					
					if(cols < selectedBgmapTextureCols || rows < selectedBgmapTextureRows)
					{
						selectedBgmapTexture = allocatedBgmapTexture;
					}
				}
			}
		}
	}

	if(!isDeleted(selectedBgmapTexture))
	{
		BgmapTexture::setSpec(selectedBgmapTexture, textureSpec);
	}

	return selectedBgmapTexture;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

BgmapTexture BgmapTextureManager::allocateTexture
(
	BgmapTextureSpec* bgmapTextureSpec, int16 minimumSegment, bool mustLiveAtEvenSegment, uint32 scValue
)
{
	uint16 id = VirtualList::getCount(this->textures);

	NM_ASSERT(id < __MAX_NUMBER_OF_BGMAPS_SEGMENTS * __NUM_BGMAPS_PER_SEGMENT, "BgmapTextureManager::allocateTileSet: depleted texture ids");

	if(__MAX_NUMBER_OF_BGMAPS_SEGMENTS * __NUM_BGMAPS_PER_SEGMENT <= id)
	{
		return NULL;
	}
	
	//if not, then allocate
	int32 segment = 
		BgmapTextureManager::doAllocate(this, id, (TextureSpec*)bgmapTextureSpec, minimumSegment, mustLiveAtEvenSegment, scValue);

	if(0 > segment)
	{
#ifdef __ALERT_BGMAP_MEMORY_DEPLETION
		Printer::setDebugMode();
		Printer::clear();

		NM_ASSERT(false, "BgmapTextureManager::allocateTileSet: BGMAP memory depleted");
#endif

		return NULL;
	}

	// Create new texture and register it
	BgmapTexture bgmapTexture = new BgmapTexture(bgmapTextureSpec, id);
	BgmapTexture::setSegment(bgmapTexture, segment);
	BgmapTexture::setOffsets(bgmapTexture, BgmapTextureManager::getXOffset(this, id), BgmapTextureManager::getYOffset(this, id));

	VirtualList::pushBack(this->textures, bgmapTexture);

	return bgmapTexture;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

int32 BgmapTextureManager::doAllocate
(
	uint16 id, TextureSpec* textureSpec, int16 minimumSegment, bool mustLiveAtEvenSegment, uint32 scValue
)
{
	int32 i = 0;
	int32 j = 0;
	int32 aux = 0;

	int32 cols = Texture::getTotalCols(textureSpec);
	int32 rows = Texture::getTotalRows(textureSpec);

	uint16 colsPad = (textureSpec->padding.cols << 1);// + (cols < 64 ? 1 : 0);
	uint16 rowsPad = (textureSpec->padding.rows << 1);// + (rows < 64 ? 1 : 0);

	int32 area = (cols + colsPad) * (rows + rowsPad);

	int16 segmentStep = 1;

	if(mustLiveAtEvenSegment)
	{
		switch(scValue)
		{
			case __WORLD_8x1:
			case __WORLD_4x2:
			case __WORLD_2x4:
			case __WORLD_1x8:
			{
				segmentStep = 8;
				break;
			}

			case __WORLD_4x1:
			case __WORLD_2x2:
			case __WORLD_1x4:
			{
				segmentStep = 4;
				break;
			}

			case __WORLD_2x1:
			case __WORLD_1x2:
			{
				segmentStep = 2;
				break;
			}
		}

		if(0 != minimumSegment % segmentStep)
		{
			minimumSegment += (segmentStep - minimumSegment % segmentStep);
		}

		NM_ASSERT(0 == minimumSegment % 2, "BgmapTextureManager::doAllocate: cannot honor request for even bgmap");
	}

	for(i = minimumSegment; i < __MAX_NUMBER_OF_BGMAPS_SEGMENTS && i < this->availableBgmapSegmentsForTextures; i += segmentStep)
	{
		int32 maximumRow = 64;
		
		// There are 4096 chars in each BGMAP segment
		if((int32)(4096 - this->usedTiles[i]) >= (int32)area)
		{
			// Check if there is space within the segment
			// We check the next so don't go to the last element
			for(j = 0; j < __NUM_BGMAPS_PER_SEGMENT - 1; j++)
			{
				// Determine the y offset inside the bgmap segment
				if(0 == this->yOffset[i][j + 1])
				{
					aux = maximumRow;
				}
				else
				{
					aux = this->yOffset[i][j + 1];
				}

				// Determine if there is still mem space (columns) in the current y offset
				if(rows + rowsPad <= aux - this->yOffset[i][j] || (0 == this->yOffset[i][j + 1]))
				{
					if(rows + rowsPad <= maximumRow - this->yOffset[i][j])
					{
						if(cols + colsPad <= 64 - this->xOffset[i][j])
						{
							// Register bgmap spec
							this->offset[id][kXOffset] = this->xOffset[i][j] + (colsPad >> 1);
							this->offset[id][kYOffset] = this->yOffset[i][j] + (rowsPad >> 1);
							this->offset[id][kCols] = cols;
							this->offset[id][kRows] = rows;

							NM_ASSERT
							(
								!mustLiveAtEvenSegment || 0 == (i % 2), 
								"BgmapTextureManager::doAllocate: cannot honor request for even bgmap"
							);

							// Increment the x offset
							this->xOffset[i][j] += cols + colsPad;

							// If the number of rows of the bgmap spec is greater than the
							// Next y offset defined, increase the next y offset
							if(this->yOffset[i][j + 1] - this->yOffset[i][j] < rows + rowsPad)
							{
								this->yOffset[i][j + 1] = this->yOffset[i][j] + rows + rowsPad;
							}
							
							// Update the number of chars defined inside the bgmap segment
							this->usedTiles[i] += area;

							// If there is a free bgmap segment
							return i;
						}
					}
					else
					{
						break;
					}
				}
				else
				{
					if(rows + rowsPad > 64 - this->yOffset[i][j])
					{
						break;
					}
				}
			}
		}
	}

	return -1;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
