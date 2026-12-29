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

#include <DisplayUnit.h>

#include "ColorUnit.h"

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' DECLARATIONS
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

extern volatile uint16* const _vipRegisters;

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' MACROS
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

// VB Color - Sacred Tech Scroll 1.0

// VCU registers (halfword indexes from 0x0307F800)
#define __VBCID0							0x00
#define __VBCID1							0x01
#define __VBCCTRL							0x03
#define __COLCTRL							0x05
#define __CBKPAL							0x06
#define __CBRTRA							0x0A
#define __CBRTRB							0x0B
#define __CBRTRC							0x0C
#define __CXCTRL							0x0D

#define __VBCID0_VALUE						0x4256
#define __VBCID1_VALUE						0x2143
#define __VBCCTRL_KEY						0xC001
#define __VBCEN								0x0001
#define __COLEN								0x0001
#define __CCEN								0x0008

// Color Attribute bit 7: the placement takes its palette from the Character Color Attribute RAM
#define __CHRSEL_PAIR						0x8080

// One byte per halfword of BGMAP space (0x00020000 - 0x0003FFFF)
#define __CELL_COLOR_ATTRIBUTES				0x8000
// One byte per object
#define __OBJECT_COLOR_ATTRIBUTES			0x0200
// One halfword (BGMAP palette byte, OBJECT palette byte) per character
#define __CHARACTER_COLOR_ATTRIBUTES		4096
// Four RGB888 entries per palette
#define __COLOR_RAM_PALETTES				256
#define __PALETTES_PER_GROUP				4
#define __PALETTE_GROUP_MASK				0x3F

// VIP registers used to make sure that drawing has stopped before switching color on
#define __XPSTTS							0x20
#define __XPBSY								0x000C

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' ATTRIBUTES
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

/// VCU registers
static volatile uint16* const _vcuRegisters 				= (uint16*)0x0307F800;

/// Cell Color Attribute RAM
static volatile uint16* const _cellColorAttributes 			= (uint16*)0x03060000;

/// OBJ Color Attribute RAM
static volatile uint16* const _objectColorAttributes 		= (uint16*)0x03070000;

/// Character Color Attribute RAM
static volatile uint16* const _characterColorAttributes 	= (uint16*)0x030A2000;

/// Color RAM
static volatile uint32* const _colorRAM 					= (uint32*)0x03079000;

/// The colors that every palette group shows until the game configures its own: the Virtual Boy's
static ColorPaletteROMSpec _defaultColorPalette =
{
	{
		__RGB(0x00, 0x00, 0x00),
		__RGB(0x40, 0x00, 0x00),
		__RGB(0x80, 0x00, 0x00),
		__RGB(0xFF, 0x00, 0x00),
	}
};

/// True if the game runs on VB Color hardware and color has been switched on
static bool _enabled 										= false;

/// The game's color configuration
static const ColorUnitSpec* _colorUnitSpec 					= NULL;

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' PUBLIC STATIC METHODS
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void ColorUnit::initialize()
{
	_enabled = false;
	_colorUnitSpec = NULL;

	if(0 == __VBC_SUPPORT)
	{
		return;
	}

	// On a Virtual Boy, nothing answers here
	if(__VBCID0_VALUE != _vcuRegisters[__VBCID0] || __VBCID1_VALUE != _vcuRegisters[__VBCID1])
	{
		return;
	}

	_vcuRegisters[__VBCCTRL] = __VBCCTRL_KEY;

	if(0 == (_vcuRegisters[__VBCCTRL] & __VBCEN))
	{
		return;
	}

	// Every placement takes its palette from the characters that it shows
	for(uint32 i = 0; i < __CELL_COLOR_ATTRIBUTES; i++)
	{
		_cellColorAttributes[i] = __CHRSEL_PAIR;
	}

	for(uint32 i = 0; i < __OBJECT_COLOR_ATTRIBUTES; i++)
	{
		_objectColorAttributes[i] = __CHRSEL_PAIR;
	}

	for(uint32 i = 0; i < __CHARACTER_COLOR_ATTRIBUTES; i++)
	{
		_characterColorAttributes[i] = 0;
	}

	for(uint32 palette = 0; palette < __COLOR_RAM_PALETTES; palette++)
	{
		for(uint32 shade = 0; shade < 4; shade++)
		{
			_colorRAM[(palette << 2) + shade] = _defaultColorPalette.colors[shade];
		}
	}

	_vcuRegisters[__CBKPAL] = 0;

	ColorUnit::setBrightnessReference(__BRIGHTNESS_DARK_RED, __BRIGHTNESS_MEDIUM_RED, __BRIGHTNESS_BRIGHT_RED);

	// CXCTRL and COLCTRL only accept changes while the display is off and XP is idle
	DisplayUnit::stopDisplaying();
	DisplayUnit::stopDrawing();

	while(0 != (_vipRegisters[__XPSTTS] & __XPBSY));

	_vcuRegisters[__CXCTRL] = __CCEN;
	_vcuRegisters[__COLCTRL] = __COLEN;

	_enabled = 0 != (_vcuRegisters[__COLCTRL] & __COLEN);
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static bool ColorUnit::isEnabled()
{
	return _enabled;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void ColorUnit::configure(const ColorUnitSpec* colorUnitSpec)
{
	_colorUnitSpec = colorUnitSpec;

	if(!_enabled || NULL == colorUnitSpec)
	{
		return;
	}

	for(uint32 group = 0; group < colorUnitSpec->numberOfPaletteGroups && group < __COLOR_UNIT_PALETTE_GROUPS; group++)
	{
		const ColorPaletteGroupSpec* colorPaletteGroupSpec = &colorUnitSpec->paletteGroups[group];

		for(uint32 palette = 0; palette < __PALETTES_PER_GROUP; palette++)
		{
			for(uint32 shade = 0; shade < 4; shade++)
			{
				_colorRAM[(((group * __PALETTES_PER_GROUP) + palette) << 2) + shade] =
					colorPaletteGroupSpec->palettes[palette].colors[shade];
			}
		}
	}

	ColorUnit::resetBackdropPaletteGroup();
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void ColorUnit::colorTiles(const TileSetSpec* tileSetSpec, uint16 offset, uint16 numberOfTiles)
{
	if(!_enabled)
	{
		return;
	}

	uint16 paletteGroups = 0;

	if(NULL != _colorUnitSpec && NULL != _colorUnitSpec->tileSetColors)
	{
		for(const TileSetColorSpec* tileSetColorSpec = _colorUnitSpec->tileSetColors; NULL != tileSetColorSpec->tileSetSpec; tileSetColorSpec++)
		{
			if(tileSetSpec == tileSetColorSpec->tileSetSpec)
			{
				paletteGroups =
					(tileSetColorSpec->bgmapPaletteGroup & __PALETTE_GROUP_MASK)
					|
					((tileSetColorSpec->objectPaletteGroup & __PALETTE_GROUP_MASK) << 8);
				break;
			}
		}
	}

	for(uint16 i = 0; i < numberOfTiles && offset + i < __CHARACTER_COLOR_ATTRIBUTES; i++)
	{
		_characterColorAttributes[offset + i] = paletteGroups;
	}
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void ColorUnit::setBackdropPaletteGroup(uint8 paletteGroup)
{
	if(!_enabled)
	{
		return;
	}

	_vcuRegisters[__CBKPAL] = (paletteGroup & __PALETTE_GROUP_MASK) * __PALETTES_PER_GROUP;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void ColorUnit::resetBackdropPaletteGroup()
{
	ColorUnit::setBackdropPaletteGroup(NULL != _colorUnitSpec ? _colorUnitSpec->backdropPaletteGroup : 0);
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void ColorUnit::setBrightnessReference(uint8 darkRed, uint8 mediumRed, uint8 brightRed)
{
	if(!_enabled && 0 == (_vcuRegisters[__VBCCTRL] & __VBCEN))
	{
		return;
	}

	int16 brightRedTerm = brightRed - (mediumRed + darkRed);

	_vcuRegisters[__CBRTRA] = darkRed;
	_vcuRegisters[__CBRTRB] = mediumRed;
	_vcuRegisters[__CBRTRC] = 0 > brightRedTerm ? 0 : brightRedTerm;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
