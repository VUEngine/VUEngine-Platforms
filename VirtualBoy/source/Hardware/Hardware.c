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

#include <stdio.h>

#include <BgmapTextureManager.h>
#include <ColorUnit.h>
#include <Communications.h>
#include <FrameBuffers.h>
#include <DebugConfig.h>
#include <Keypad.h>
#include <ObjectTextureManager.h>
#include <Printer.h>
#include <Rumble.h>
#include <SoundManager.h>
#include <Sprite.h>
#include <SRAM.h>
#include <Timer.h>
#include <Utilities.h>
#include <DisplayUnit.h>
#include <SoundUnit.h>
#include <BgmapSprite.h>
#include <GameState.h>
#include <MBgmapSprite.h>
#include <SpriteManager.h>
#include <Stage.h>
#include <Texture.h>
#include <VUEngine.h>

#include <Hardware.h>

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' DECLARATIONS
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

extern uint32 keyVector;
extern uint32 timVector;
extern uint32 croVector;
extern uint32 comVector;
extern uint32 vipVector;
extern uint32 zeroDivisionVector;
extern uint32 invalidOpcodeVector;
extern uint32 floatingPointVector;

extern uint32 _dramBssEnd;
extern uint32 _dramDataStart;

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' DATA
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

typedef const struct ROMInfo
{
	// Game Title
	char title[20];

	// Reserved
	uint8 reserved[5];

	// Published ID
	char publisherID[2];

	// Published ID
	char gameID[4];

	// ROM Version
	uint8 version;

} ROMInfo;

ROMInfo romInfo __attribute__((section(".rominfo"))) =
{
	__GAME_TITLE,
	{__VBC_SUPPORT, 0x00, 0x00, 0x00, 0x00},
	__MAKER_CODE,
	__GAME_CODE,
	__ROM_VERSION
};

// Authorization lists of the singletons the platform declares (see Singleton::secure): the classes (and their
// subclasses) that may get each instance. Core owns the lists of the singletons it declares, even if the
// platform implements them (DisplayUnit, Timer...)
#ifndef __RELEASE

const ClassPointer SRAMAuthorizedClasses[] =
{
	typeofclass(Hardware),
	typeofclass(VUEngine),
	NULL
};

// Not registered (these singletons aren't secured)
const ClassPointer BgmapTextureManagerAuthorizedClasses[] =
{
	typeofclass(GameState),
	typeofclass(Printer),
	typeofclass(SpriteManager),
	typeofclass(Stage),
	typeofclass(Texture),
	typeofclass(VUEngine),
	NULL
};

const ClassPointer ObjectTextureManagerAuthorizedClasses[] =
{
	typeofclass(Texture),
	NULL
};

const ClassPointer ParamTableManagerAuthorizedClasses[] =
{
	typeofclass(BgmapSprite),
	typeofclass(GameState),
	typeofclass(MBgmapSprite),
	typeofclass(Printer),
	typeofclass(SpriteManager),
	NULL
};

const ClassPointer RumbleAuthorizedClasses[] =
{
	typeofclass(Hardware),
	typeofclass(VUEngine),
	NULL
};

#endif

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' ATTRIBUTES
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

uint8* const _hardwareRegisters 	= (uint8*)0x02000000;
int32 _exceptionLinkPointer 		= 0;
int32 _exceptionStackPointer 		= 0;
bool _stackHeadroomViolation 		= false;
bool _enabledInterrupts 			= false;
int16 _suspendInterruptRequest 		= 0;
uint32 _wramSample 					__attribute__((section(".dram_dirty"))) __attribute__((unused));
uint32 _sramSample 					__attribute__((section(".dram_dirty"))) __attribute__((unused));

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' PUBLIC STATIC METHODS
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void Hardware::initialize()
{
	Hardware::disableInterrupts();

	// Set ROM waiting to 1 cycle
	_hardwareRegisters[__WCR] |= 0x0001;

	// Check memory map before anything else
	Hardware::checkMemoryMap();

	// Setup interrupts
	Hardware::setInterruptVectors();
	Hardware::setInterruptLevel(0);
	Hardware::setExceptionVectors();

	// Reset the hardware managers
	Hardware::reset();

	// Switch the VB Color's color path on if the game supports it and runs on one
	ColorUnit::initialize();

	TextureManager::registerManager(TextureManager::safeCast(BgmapTextureManager::getInstance()));
	TextureManager::registerManager(TextureManager::safeCast(ObjectTextureManager::getInstance()));

#ifndef __DISABLE_DISPLAY_STABILIZATION
	// Wait for the display to stablize
	Hardware::stablizeDisplay();
#endif
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void Hardware::reset()
{
	Hardware::suspendInterrupts();

	// Reset hardware managers
	Communications::reset();
	FrameBuffers::reset();
	Keypad::reset();
	Rumble::reset();
	SoundUnit::reset();
	SRAM::reset();
	Timer::reset();
	DisplayUnit::reset();

	Hardware::resumeInterrupts();

	CACHE_RESET;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void Hardware::secure()
{
#ifndef __RELEASE
	SRAM::secure(&SRAMAuthorizedClasses);
#endif
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void Hardware::print(int32 x, int32 y)
{
	Printer::text("HARDWARE STATUS", x, y++, NULL);

	int32 auxY = y;
	int32 xDisplacement = 5;

	// Print registries' status to know the call source
	Printer::text("PSW:" , x, ++auxY, NULL);
	Printer::hex(Hardware::getPSW(), x + xDisplacement, auxY, 4, NULL);
	Printer::text("SP:" , x, ++auxY, NULL);
	Printer::hex(Hardware::getStackPointer(), x + xDisplacement, auxY, 4, NULL);
	Printer::text("LP:" , x, ++auxY, NULL);
	Printer::hex(Hardware::getLinkPointer(), x + xDisplacement, auxY++, 4, NULL);

	Printer::text("Hardware\nRegisters", x, ++auxY, NULL);
	auxY+=2;
	Printer::text("WCR:", x, ++auxY, NULL);
	Printer::hex(_hardwareRegisters[__WCR], x + xDisplacement, auxY, 4, NULL);
	Printer::text("CCR:", x, ++auxY, NULL);
	Printer::hex(_hardwareRegisters[__CCR], x + xDisplacement, auxY, 4, NULL);
	Printer::text("CCSR:", x, ++auxY, NULL);
	Printer::hex(_hardwareRegisters[__CCSR], x + xDisplacement, auxY, 4, NULL);
	Printer::text("CDTR:", x, ++auxY, NULL);
	Printer::hex(_hardwareRegisters[__CDTR], x + xDisplacement, auxY, 4, NULL);
	Printer::text("CDRR:", x, ++auxY, NULL);
	Printer::hex(_hardwareRegisters[__CDRR], x + xDisplacement, auxY, 4, NULL);
	Printer::text("SDLR:", x, ++auxY, NULL);
	Printer::hex(_hardwareRegisters[__SDLR], x + xDisplacement, auxY, 4, NULL);
	Printer::text("SDHR:", x, ++auxY, NULL);
	Printer::hex(_hardwareRegisters[__SDHR], x + xDisplacement, auxY, 4, NULL);
	Printer::text("TLR:", x, ++auxY, NULL);
	Printer::hex(_hardwareRegisters[__TLR], x + xDisplacement, auxY, 4, NULL);
	Printer::text("THR:", x, ++auxY, NULL);
	Printer::hex(_hardwareRegisters[__THR], x + xDisplacement, auxY, 4, NULL);
	Printer::text("TCR:", x, ++auxY, NULL);
	Printer::hex(_hardwareRegisters[__TCR], x + xDisplacement, auxY, 4, NULL);
	Printer::text("WCR:", x, ++auxY, NULL);
	Printer::hex(_hardwareRegisters[__WCR], x + xDisplacement, auxY, 4, NULL);
	Printer::text("SCR:", x, ++auxY, NULL);
	Printer::hex(_hardwareRegisters[__SCR], x + xDisplacement, auxY, 4, NULL);

	auxY = y + 4;
	x += 11;
	xDisplacement = 8;

	DisplayUnit::print(x, y);

//	Printer::hex(Hardware::readKeypad(Hardware::getInstance()), 38, 5, 4, NULL);
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void Hardware::printStackStatus(int32 x, int32 y, bool resumed)
{
	int32 sp;
	asm
	(
		"mov	sp, %0"
		: "=r" (sp)
	);

	int32 room = sp - (int32)&_bssEnd;

	if(resumed)
	{
		if((__SCREEN_WIDTH_IN_TILES) < x + Math::getDigitsCount(room) + 13)
		{
			x = (__SCREEN_WIDTH_IN_TILES) - Math::getDigitsCount(room) - 13;
		}

		Printer::text("   STACK'S ROOM		" , x - 3, y, NULL);
		Printer::int32(room, x + 13, y, NULL);
	}
	else
	{
		if((__SCREEN_WIDTH_IN_TILES) - 1 < Math::getDigitsCount(room) + 15)
		{
			x = (__SCREEN_WIDTH_IN_TILES) - 1 - Math::getDigitsCount(room) - 11;
		}

		Printer::text("   STACK'S STATUS" , x - 3, y, NULL);
		Printer::text("Bss' end:" , x, ++y, NULL);
		Printer::hex((int32)&_bssEnd, x + 15, y, 4, NULL);
		Printer::text("Stack Pointer:" , x, ++y, NULL);
		Printer::hex(sp, x + 15, y, 4, NULL);
		Printer::text("Minimum Room:		   " , x, ++y, NULL);
		Printer::int32(__STACK_HEADROOM, x + 15, y, NULL);
		Printer::text("Actual Room:		   " , x, ++y, NULL);
		Printer::int32(room, x + 15, y, NULL);
		Printer::text("Overflow:		   " , x, ++y, NULL);
		Printer::int32(__STACK_HEADROOM - room, x + 15, y, NULL);
	}
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' PRIVATE STATIC METHODS
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void Hardware::stablizeDisplay()
{
	TimerConfiguration timerConfiguration =
	{
		/// Timer's resolution (__TIMER_100US or __TIMER_20US)
		__TIMER_100US,

		/// Target elapsed time between timer interrupts
		10,

		/// Timer interrupt's target time units
		kMS
	};

	Hardware::enableInterrupts();
	Timer::setConfiguration(timerConfiguration);
	Timer::wait(4000);
	Timer::disable();
	Hardware::disableInterrupts();
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void Hardware::checkMemoryMap()
{
	if((uint32)&_dramDataStart < __WORLD_SPACE_BASE_ADDRESS && (uint32)&_dramBssEnd >= __WORLD_SPACE_BASE_ADDRESS)
	{
		Printer::setDebugMode();
		int32 y = 15;
		uint32 missingSpace = (uint32)&_dramBssEnd - __WORLD_SPACE_BASE_ADDRESS;
		uint32 recommendedDramStart = (uint32)&_dramDataStart - missingSpace;
		uint32 recommendedDramSize = (__WORLD_SPACE_BASE_ADDRESS - recommendedDramStart);
		uint32 recommendedBgmapSegments = (recommendedDramStart - __BGMAP_SPACE_BASE_ADDRESS) / 8192;

		Printer::text("Increase the dram section in the vb.ld file", 1, y++, NULL);
		Printer::text("Missing space: ", 1, ++y, NULL);
		Printer::int32(missingSpace, 17, y, NULL);
		Printer::text("Bytes ", 17 + Math::getDigitsCount(missingSpace) + 1, y++, NULL);
		Printer::text("WORLD space: ", 1, ++y, NULL);
		Printer::hex((uint32)__WORLD_SPACE_BASE_ADDRESS, 17, y, 4, NULL);
		Printer::text("DRAM start: ", 1, ++y, NULL);
		Printer::hex((uint32)&_dramDataStart, 17, y, 4, NULL);
		Printer::text("DRAM end: ", 1, ++y, NULL);
		Printer::hex((uint32)&_dramBssEnd, 17, y++, 4, NULL);
		Printer::text("Suggested DRAM start: ", 1, ++y, NULL);
		Printer::hex(recommendedDramStart, 25, y, 4, NULL);
		Printer::text("Suggested DRAM size: ", 1, ++y, NULL);
		Printer::int32(recommendedDramSize, 25, y, NULL);
		Printer::text("Bytes ", 25 + Math::getDigitsCount(recommendedDramSize) + 1, y++, NULL);
		Printer::text("Maximum BGMAP segments: ", 1, ++y, NULL);
		Printer::int32(recommendedBgmapSegments, 25, y, NULL);

		NM_ASSERT(false, "Hardware::checkMemoryMap: DRAM section overflow");
	}
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void Hardware::croInterruptHandler()
{
	Printer::text("EXP cron", 48 - 13, 0, NULL);
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void Hardware::setInterruptVectors()
{
	keyVector = (uint32)Keypad::interruptHandler;
	timVector = (uint32)Timer::interruptHandler;
	croVector = (uint32)Hardware::croInterruptHandler;
	comVector = (uint32)Communications::interruptHandler;
	vipVector = (uint32)DisplayUnit::interruptHandler;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void Hardware::setExceptionVectors()
{
	zeroDivisionVector = (uint32)Hardware::zeroDivisionException;
	invalidOpcodeVector = (uint32)Hardware::invalidOpcodeException;
	floatingPointVector = (uint32)Hardware::floatingPointException;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static int32 Hardware::getInterruptLevel()
{
	int32 level;

	asm
	(
		"stsr	sr5, r6			\n\t"	  \
		"shr	0x10, r6		\n\t"	  \
		"andi	0x000F, r6, r6	\n\t"	  \
		"mov	r6, %0			\n\t"
		: "=r" (level) // Output
		: // Input
		: "r6" // Clobber
	);

	return level;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static int32 Hardware::getStackPointer()
{
	int32 sp;

	asm
	(
		"mov	sp, %0"
		: "=r" (sp) // Output
	);

	return sp;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static int32 Hardware::getLinkPointer()
{
	int32 lp;

	asm
	(
		"mov	lp, %0"
		: "=r" (lp) // Output
	);

	return lp;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static int32 Hardware::getPSW()
{
	int32 psw;

	asm
	(
		"stsr	psw, %0"
		: "=r" (psw) // Output
	);

	return psw;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void Hardware::zeroDivisionException()
{
#ifndef __SHIPPING
	uint32 eipc __attribute__((unused)) = 0;
	// Save EIPC
    asm
	(
		"stsr	eipc, r10		\n\t"      \
		"mov	r10, %[eipc]	\n\t"
		: [eipc] "=r" (eipc)
		: // No Input
		: "r10" // regs used
    );

	Error::triggerException("Zero division", NULL);
#endif
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void Hardware::invalidOpcodeException()
{
#ifndef __SHIPPING

	asm
	(
		"mov	sp, %0"
		: "=r" (_exceptionStackPointer)
	);

	asm
	(
		"mov lp,%0  "
		: "=r" (_exceptionLinkPointer)
	);

	uint32 eipc  __attribute__((unused)) = 0;
	// Save EIPC
    asm
	(
		"stsr	eipc, r10		\n\t"      \
		"mov	r10, %[eipc]	\n\t"
		: [eipc] "=r" (eipc)
		: // No Input
		: "r10" // regs used
    );

	uint32 fepc  __attribute__((unused)) = 0;
	// Save FEPC
    asm
	(
		"stsr	fepc, r11		\n\t"      \
		"mov	r11, %[fepc]	\n\t"
		: [fepc] "=r" (fepc)
		: // No Input
		: "r11" // regs used
    );

	uint32 ecr  __attribute__((unused)) = 0;
	// Save ECR
    asm
	(
		"stsr	ecr, r12		\n\t"      \
		"mov	r12, %[ecr]		\n\t"
		: [ecr] "=r" (ecr)
		: // No Input
		: "r12" // regs used
    );

	Error::triggerException("Invalid opcode", NULL);
#endif
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void Hardware::floatingPointException()
{
#ifndef __SHIPPING

	asm
	(
		"mov sp,%0  "
		: "=r" (_exceptionStackPointer)
	);

	asm
	(
		"mov lp,%0  "
		: "=r" (_exceptionLinkPointer)
	);

	uint32 eipc __attribute__((unused)) = 0;
	// Save EIPC
    asm
	(
		"stsr	eipc, r10		\n\t"      \
		"mov	r10, %[eipc]	\n\t"
		: [eipc] "=r" (eipc)
		: // No Input
		: "r10" // regs used
    );

	uint32 fepc __attribute__((unused)) = 0;
	// Save FEPC
    asm
	(
		"stsr	fepc, r11		\n\t"      \
		"mov	r11, %[fepc]	\n\t"
		: [fepc] "=r" (fepc)
		: // No Input
		: "r11" // regs used
    );

	uint32 ecr __attribute__((unused)) = 0;
	// Save ECR
    asm
	(
		"stsr	ecr, r12		\n\t"      \
		"mov	r12, %[ecr]		\n\t"
		: [ecr] "=r" (ecr)
		: // No Input
		: "r12" // regs used
    );

	Error::triggerException("Floating point exception", NULL);
#endif
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// GLOBAL METHODS REDEFINITIONS
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

/// Redefinition of memcpy
__attribute__ ((unused)) static void* memcpy(void *destination, const void *source, size_t numberOfBytes)
{
	uint8* finalSource = (uint8*)source + numberOfBytes / sizeof(uint32) + __MODULO(numberOfBytes, sizeof(uint32));

	asm
	(
		"jr		end%=		\n\t"	  \
		"loop%=:			\n\t"	  \
		"ld.w	0[%1], r10	\n\t"	  \
		"st.w	r10, 0[%0] 	\n\t"	  \
		"add	4, %0		\n\t"	  \
		"add	4, %1		\n\t"	  \
		"end%=:				\n\t"	  \
		"cmp	%1, %2		\n\t"	  \
		"bgt	loop%=		\n\t"
		: // No Output
		: "r" (destination), "r" (source), "r" (finalSource)
		: "r10" // regs used
	);

	return destination;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
