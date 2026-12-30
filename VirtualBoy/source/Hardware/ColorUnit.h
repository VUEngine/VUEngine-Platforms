/*
 * VUEngine Core
 *
 * © Jorge Eremiev <jorgech3@gmail.com> and Christian Radke <c.radke@posteo.de>
 *
 * For the full copyright and license information, please view the LICENSE file
 * that was distributed with this source code.
 */

#ifndef COLOR_UNIT_H_
#define COLOR_UNIT_H_

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// INCLUDES
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

#include <Object.h>
#include <TileSet.h>

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' MACROS
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

/// VB Color support code written to the ROM header (0x00: Virtual Boy only, 0x80: VB Color enhanced,
/// 0xC0: VB Color only). Any value other than zero also makes the engine switch on the VB Color's
/// color path when it detects the hardware.
#ifndef __VBC_SUPPORT
#define __VBC_SUPPORT							0x00
#endif

/// Number of palette groups that the Character Color Attribute RAM can select
#define __COLOR_UNIT_PALETTE_GROUPS				64

/// Builds an RGB888 Color RAM entry
#define __RGB(red, green, blue)					\
	((uint32)((red) & 0xFF) | ((uint32)((green) & 0xFF) << 8) | ((uint32)((blue) & 0xFF) << 16))

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' DATA
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

/// The four RGB888 colors (see __RGB) that a palette group shows for the four shades of the frame buffer
/// @memberof ColorUnit
typedef struct ColorPaletteSpec
{
	/// Colors for the shades 0 (black) to 3 (bright red) of the frame buffer
	uint32 colors[4];

} ColorPaletteSpec;

/// A ColorPaletteSpec that is stored in ROM
/// @memberof ColorUnit
typedef const ColorPaletteSpec ColorPaletteROMSpec;

/// The four palettes of a palette group; BGMAP and OBJECT placements pick one of them with the same palette
/// index (0 - 3) that selects their GPLT/JPLT register
/// @memberof ColorUnit
typedef struct ColorPaletteGroupSpec
{
	/// Palettes for the palette indexes 0 to 3
	ColorPaletteSpec palettes[4];

} ColorPaletteGroupSpec;

/// A ColorPaletteGroupSpec that is stored in ROM
/// @memberof ColorUnit
typedef const ColorPaletteGroupSpec ColorPaletteGroupROMSpec;

/// Palette group that the tiles of a tile set show
/// @memberof ColorUnit
typedef struct TileSetColorSpec
{
	/// Tile set whose tiles are colored
	const TileSetSpec* tileSetSpec;

	/// Palette group (0 to __COLOR_UNIT_PALETTE_GROUPS - 1) used when the tiles are placed in BGMAP space
	uint8 bgmapPaletteGroup;

	/// Palette group (0 to __COLOR_UNIT_PALETTE_GROUPS - 1) used when the tiles are placed in OBJECT space
	uint8 objectPaletteGroup;

	/// Optional palette group of each tile, for BGMAP and OBJECT space alike; NULL to use bgmapPaletteGroup and
	/// objectPaletteGroup for all tiles
	const uint8* tilePaletteGroups;

	/// Optional pixel map of each tile: 0 for none, n for the n-th pixel map in pixelMaps; NULL for none
	const uint16* tilePixelMaps;

	/// Pixel maps, 64 bytes each: per pixel of the 8x8 tile (row by row), 0 to show the tile's palette group or
	/// an absolute palette (1 - 254: palette group * 4 + palette index); 0xFF hides the pixel
	const uint8* pixelMaps;

	/// Number of pixel maps in pixelMaps
	uint16 numberOfPixelMaps;

} TileSetColorSpec;

/// A TileSetColorSpec that is stored in ROM
/// @memberof ColorUnit
typedef const TileSetColorSpec TileSetColorROMSpec;

/// Color configuration of a game
/// @memberof ColorUnit
typedef struct ColorUnitSpec
{
	/// Array of palette groups, palette group n being the n-th entry
	const ColorPaletteGroupSpec* paletteGroups;

	/// Number of entries in paletteGroups
	uint8 numberOfPaletteGroups;

	/// Palette group used for the backdrop
	uint8 backdropPaletteGroup;

	/// NULL terminated array of the tile sets' palette groups; the tiles of tile sets not listed use
	/// palette group 0. Their pixel maps take the VCU's Pixel Color Slots in the order of this array, all of
	/// them together up to the slots that the hardware has (1024 on VB Color 1.0)
	const TileSetColorSpec* tileSetColors;

} ColorUnitSpec;

/// A ColorUnitSpec that is stored in ROM
/// @memberof ColorUnit
typedef const ColorUnitSpec ColorUnitROMSpec;

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' DECLARATION
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

/// Class ColorUnit
///
/// Inherits from Object
///
/// Manages the VB Color's Virtual Color Unit (VCU). The tiles are colored by tile set through the Character
/// Color Attribute RAM, so BGMAP and OBJECT placements don't have to be touched.
static class ColorUnit : Object
{
	/// Detect the VB Color hardware and, if __VBC_SUPPORT is set, switch its color path on. Must be called
	/// while the display and drawing are off.
	static void initialize();

	/// Check if the color path is switched on.
	/// @return True if the game runs on VB Color hardware with color switched on
	static bool isEnabled();

	/// Apply a color configuration: write its palettes to Color RAM and use its tile sets' palette groups
	/// for every tile set written from now on.
	/// @param colorUnitSpec: Color configuration
	static void configure(const ColorUnitSpec* colorUnitSpec);

	/// Write the palette groups of the tiles of a tile set to the Character Color Attribute RAM.
	/// @param tileSetSpec: Spec of the tile set
	/// @param offset: Index of the tile set's first tile in TILE space
	/// @param numberOfTiles: Number of tiles of the tile set
	static void colorTiles(const TileSetSpec* tileSetSpec, uint16 offset, uint16 numberOfTiles);

	/// Show the backdrop with another palette group than the configuration's; the backdrop's palette group
	/// also colors whatever the CPU writes into the frame buffers over the backdrop.
	/// @param paletteGroup: Palette group (0 to __COLOR_UNIT_PALETTE_GROUPS - 1)
	static void setBackdropPaletteGroup(uint8 paletteGroup);

	/// Show the backdrop with the configuration's palette group again.
	static void resetBackdropPaletteGroup();

	/// Set the brightness at which the colors of Color RAM are shown unchanged, so the brightness registers
	/// also apply to colors.
	/// @param darkRed: Standard BRTA value
	/// @param mediumRed: Standard BRTB value
	/// @param brightRed: Standard brightness of shade 3 (BRTA + BRTB + BRTC)
	static void setBrightnessReference(uint8 darkRed, uint8 mediumRed, uint8 brightRed);
}

#endif
