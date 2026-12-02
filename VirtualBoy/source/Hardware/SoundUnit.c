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

#include <Singleton.h>
#include <Timer.h>
#include <VirtualList.h>

#include <SoundUnit.h>

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' DECLARATIONS
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

friend class VirtualNode;
friend class VirtualList;

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' MACROS
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

#undef __TILE_DARK_RED_BOX
#define __TILE_DARK_RED_BOX						'\x0E'
#undef __TILE_BRIGHT_RED_BOX
#define __TILE_BRIGHT_RED_BOX					'\x10'

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' DATA
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

typedef struct SoundSourceEntry
{
	int16 soundSourceIndex;
	Waveform* waveform;

} SoundSourceEntry;


//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' ATTRIBUTES
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

/// Pointer to the hardware's sound registers
static SoundSource* const _soundSources = (SoundSource*)__SOUND_SOURCES_ADRESS;

/// List of queued sound source configurations
static VirtualList _queuedSoundSourceConfigurationRequests = NULL;

/// Mapping of VSU sound source configurations
static SoundSourceConfiguration _soundSourceConfigurations[__TOTAL_SOUND_SOURCES];

/// Mapping of waveworms
static Waveform _waveforms[__TOTAL_WAVEFORMS];

/// Elapsed ticks
static uint32 _ticks = 0;

/// If false and if there are no sound sources availables at the time of request,
/// the petition is ignored
static bool _allowQueueingSoundRequests = false;

/// Flag to skip sound source releasing if not necessary
static bool _haveUsedSoundSources = false;

/// Flag to skip pending sound source dispatching if not necessary
static bool _haveQueuedRequests = false;

/// Sound source that was stopped by a waveform write but not restarted
/// because it is about to be reconfigured (it must be keyed on again)
static int16 _soundSourceIndexPendingRestart = -1;

/// Last modulation table written to the VSU
static const int8* _modulationData = NULL;

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' PUBLIC STATIC METHODS
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void SoundUnit::applySoundSourceConfiguration(const SoundSourceConfigurationRequest* soundSourceConfigurationRequest)
{
	SoundSourceEntry soundSourceEntry = 
		SoundUnit::findSoundSource
		(
			soundSourceConfigurationRequest->requesterId, 
			soundSourceConfigurationRequest->requesterSpec,
			soundSourceConfigurationRequest->type, 
			soundSourceConfigurationRequest->priority, 
			soundSourceConfigurationRequest->SxRAM
		);

	if(0 > soundSourceEntry.soundSourceIndex)
	{
		if(_allowQueueingSoundRequests && !soundSourceConfigurationRequest->skip)
		{
			SoundUnit::registerQueuedSoundSourceConfigurationRequest(soundSourceConfigurationRequest);
		}
	}
	else
	{
		SoundUnit::configureSoundSource(soundSourceConfigurationRequest, soundSourceEntry);
	}
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void SoundUnit::stopSoundSourcesUsedBy(uint32 requesterId)
{
	for(int16 i = 0; i < __TOTAL_SOUND_SOURCES; i++)
	{
		if(requesterId == _soundSourceConfigurations[i].requesterId)
		{
			_soundSourceConfigurations[i].requesterId = 0;
			_soundSourceConfigurations[i].requesterSpec = 0;
			_soundSourceConfigurations[i].timeout = 0;
			_soundSourceConfigurations[i].waveform = NULL;
			_soundSourceConfigurations[i].SxINT = 0;
			_soundSourceConfigurations[i].soundSource->SxINT = 0;
			_soundSourceConfigurations[i].priority = -1;
		}
	}	

	for(VirtualNode node = _queuedSoundSourceConfigurationRequests->head, nextNode = NULL; NULL != node; node = nextNode)
	{
		nextNode = node->next;

		SoundSourceConfigurationRequest* queuedSoundSourceConfigurationRequest = (SoundSourceConfigurationRequest*)node->data;

		if(requesterId == queuedSoundSourceConfigurationRequest->requesterId)
		{
			VirtualList::removeNode(_queuedSoundSourceConfigurationRequests, node);
			delete queuedSoundSourceConfigurationRequest;
		}
	}
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static const SoundSourceConfiguration* SoundUnit::getSoundSourceConfigurations()
{
	return _soundSourceConfigurations;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

#ifndef __SHIPPING
static void SoundUnit::print(int32 x, int32 y)
{
	int32 xDisplacement = 15;
	int32 yDisplacement = y;

	int32 i = 0;

	// Reset all sounds and channels
	for(i = 0; i < __TOTAL_SOUND_SOURCES; i++)
	{
		int32 y = yDisplacement;

		SoundUnit::printSoundSourceConfiguration(&_soundSourceConfigurations[i], x, y);
		
		x += xDisplacement;
		if(x > 47 - xDisplacement)
		{
			x = 1;
			yDisplacement += 15;
		}
	}
}
#endif

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

#ifndef __SHIPPING
static void SoundUnit::printWaveFormStatus(int32 x, int32 y)
{
	for(uint32 i = 0; i < __TOTAL_WAVEFORMS; i++)
	{
		PRINT_TEXT("           ", x, y + _waveforms[i].index);
		PRINT_INT(_waveforms[i].index, x, y + _waveforms[i].index);
		PRINT_INT(_waveforms[i].inUse, x + 4, y + _waveforms[i].index);
		PRINT_HEX((uint32)_waveforms[i].data, x + 8, y + _waveforms[i].index);
	}
}
#endif

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

#ifndef __SHIPPING
static void SoundUnit::printSoundSourceConfiguration
(
	const SoundSourceConfiguration* soundSourceConfiguration, int16 x, int y
)
{
	if(NULL == soundSourceConfiguration)
	{
		return;
	}

	PRINT_TEXT("TIMEO:         ", x, ++y);
	PRINT_INT(soundSourceConfiguration->timeout, x + 7, y);

	PRINT_TEXT("SXINT:         ", x, ++y);
	PRINT_HEX_EXT(soundSourceConfiguration->SxINT, x + 7, y, 2);

	PRINT_TEXT("SXLRV:         ", x, ++y);
	PRINT_HEX_EXT(soundSourceConfiguration->SxLRV, x + 7, y, 2);

	PRINT_TEXT("SXFQL:         ", x, ++y);
	PRINT_HEX_EXT(soundSourceConfiguration->SxFQL, x + 7, y, 2);

	PRINT_TEXT("SXFQH:         ", x, ++y);
	PRINT_HEX_EXT(soundSourceConfiguration->SxFQH, x + 7, y, 2);

	PRINT_TEXT("SXEV0:         ", x, ++y);
	PRINT_HEX_EXT(soundSourceConfiguration->SxEV0, x + 7, y, 2);

	PRINT_TEXT("SXEV1:         ", x, ++y);
	PRINT_HEX_EXT(soundSourceConfiguration->SxEV1, x + 7, y, 2);

	PRINT_TEXT("SXRAM:         ", x, ++y);
	PRINT_HEX_EXT(0x0000FFFF & (uint32)soundSourceConfiguration->SxRAM, x + 7, y, 2);

	PRINT_TEXT("SXSWP:         ", x, ++y);
	PRINT_HEX_EXT(soundSourceConfiguration->SxSWP, x + 7, y, 2);
}
#endif

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

#ifndef __SHIPPING
static void SoundUnit::printChannels(int32 x, int32 y)
{
	uint16 totalVolume = 0;

	for(uint16 i = 0; i < __TOTAL_SOUND_SOURCES; i++)
	{
		uint16 volume = _soundSourceConfigurations[i].SxLRV;

		totalVolume += volume;

		uint16 leftVolume = (volume) >> 4;
		uint16 rightVolume = (volume & 0x0F);

		uint16 frequency = (_soundSourceConfigurations[i].SxFQH << 4) | _soundSourceConfigurations[i].SxFQL;

		uint16 leftValue = 0;
		uint16 rightValue = 0;

		leftValue = ((frequency * leftVolume) / __MAXIMUM_VOLUME) >> 4;
		rightValue = ((frequency * rightVolume) / __MAXIMUM_VOLUME) >> 4;

		char boxesArray[] = 
		{
			__TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX,
			__TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX,
			__TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX,
			'C', '0' + i + 1,
			__TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX,
			__TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX,
			__TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX, __TILE_DARK_RED_BOX,
			'\0'
		};

		for(uint16 j = 0; j < leftValue && 15 > j; j++)
		{
			boxesArray[15 - j - 1] = __TILE_BRIGHT_RED_BOX;
		}

		for(uint16 j = 0; j < rightValue && 15 > j; j++)
		{
			boxesArray[15 + 2 + j] = __TILE_BRIGHT_RED_BOX;
		}

		PRINT_TEXT(boxesArray, x, y);

		y++;
	}
}
#endif

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void SoundUnit::reset()
{
	SoundUnit::getInstance();

	Timer::removeEventListener(Timer::getInstance(), ListenerObject::safeCast(SoundUnit::getInstance()), kEventTimerInterrupt);

	if(NULL == _queuedSoundSourceConfigurationRequests)
	{
		_queuedSoundSourceConfigurationRequests = new VirtualList();	
	}

	SoundUnit::stopAllSounds();
	SoundUnit::enableQueue();

	_ticks = 0;
	_allowQueueingSoundRequests = true;
	_haveUsedSoundSources = false;
	_haveQueuedRequests = false;
	_soundSourceIndexPendingRestart = -1;
	_modulationData = NULL;

	VirtualList::deleteData(_queuedSoundSourceConfigurationRequests);

	for(int16 i = 0; i < __TOTAL_WAVEFORMS; i++)
	{
		_waveforms[i].index = i;
		_waveforms[i].inUse = false;
		_waveforms[i].wave = __WAVE_ADDRESS(i);
		_waveforms[i].data = NULL;
		_waveforms[i].crc = 0;

		for(uint32 j = 0; j < 128; j++)
		{
			_waveforms[i].wave[j] = 0;
		}
	}

	uint8* modulationData = __MODULATION_DATA;

	for(int16 i = 0; i < __MODULATION_DATA_ENTRIES; i++)
	{
		modulationData[i << 2] = 0;
	}

	for(int16 i = 0; i < __TOTAL_NORMAL_CHANNELS; i++)
	{
		_soundSourceConfigurations[i].type = kSoundSourceNormal;
	}

	for(int16 i = __TOTAL_NORMAL_CHANNELS; i < __TOTAL_NORMAL_CHANNELS + __TOTAL_MODULATION_CHANNELS; i++)
	{
		_soundSourceConfigurations[i].type = kSoundSourceModulation;
	}

	for
	(
		int16 i = __TOTAL_NORMAL_CHANNELS + __TOTAL_MODULATION_CHANNELS; 
		i < __TOTAL_NORMAL_CHANNELS + __TOTAL_MODULATION_CHANNELS + __TOTAL_NOISE_CHANNELS; 
		i++
	)
	{
		_soundSourceConfigurations[i].type = kSoundSourceNoise;
	}

	for(int16 i = 0; i < __TOTAL_SOUND_SOURCES; i++)
	{
		_soundSourceConfigurations[i].requesterId = 0;
		_soundSourceConfigurations[i].requesterSpec = 0;
		_soundSourceConfigurations[i].soundSource = &_soundSources[i];
		_soundSourceConfigurations[i].waveform = NULL;
		_soundSourceConfigurations[i].timeout = 0;
		_soundSourceConfigurations[i].SxLRV = 0;
		_soundSourceConfigurations[i].SxFQL = 0;
		_soundSourceConfigurations[i].SxFQH = 0;
		_soundSourceConfigurations[i].SxEV0 = 0;
		_soundSourceConfigurations[i].SxEV1 = 0;
		_soundSourceConfigurations[i].SxRAM = 0;
		_soundSourceConfigurations[i].SxSWP = 0;
		_soundSourceConfigurations[i].SxINT = 0;
		_soundSourceConfigurations[i].priority = -1;
		_soundSourceConfigurations[i].waveform = NULL;
		_soundSourceConfigurations[i].soundSource->SxLRV = _soundSourceConfigurations[i].SxLRV;
		_soundSourceConfigurations[i].soundSource->SxFQL = _soundSourceConfigurations[i].SxFQL;
		_soundSourceConfigurations[i].soundSource->SxFQH = _soundSourceConfigurations[i].SxFQH;
		_soundSourceConfigurations[i].soundSource->SxEV0 = _soundSourceConfigurations[i].SxEV0;
		_soundSourceConfigurations[i].soundSource->SxEV1 = _soundSourceConfigurations[i].SxEV1;
		_soundSourceConfigurations[i].soundSource->SxRAM = 0;
		_soundSourceConfigurations[i].soundSource->SxSWP = _soundSourceConfigurations[i].SxSWP;
		_soundSourceConfigurations[i].soundSource->SxINT = _soundSourceConfigurations[i].SxINT;
	}
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void SoundUnit::stopAllSounds()
{
	for(int16 i = 0; i < __TOTAL_SOUND_SOURCES; i++)
	{
		_soundSourceConfigurations[i].requesterId = 0;
		_soundSourceConfigurations[i].requesterSpec = 0;
		_soundSourceConfigurations[i].waveform = NULL;
		_soundSourceConfigurations[i].timeout = 0;
		_soundSourceConfigurations[i].SxLRV = 0;
		_soundSourceConfigurations[i].SxFQL = 0;
		_soundSourceConfigurations[i].SxFQH = 0;
		_soundSourceConfigurations[i].SxEV0 = 0;
		_soundSourceConfigurations[i].SxEV1 = 0;
		_soundSourceConfigurations[i].SxRAM = 0;
		_soundSourceConfigurations[i].SxSWP = 0;
		_soundSourceConfigurations[i].SxINT = 0;
		_soundSourceConfigurations[i].priority = -1;
	}

	// Forget the cached waveforms: after stopping everything, other systems (ie: the PCM player)
	// are free to write the VSU's waveform RAM, so its contents can no longer be trusted
	for(int16 i = 0; i < __TOTAL_WAVEFORMS; i++)
	{
		_waveforms[i].inUse = false;
		_waveforms[i].data = NULL;
		_waveforms[i].crc = 0;
	}

	__SSTOP = 0x01;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void SoundUnit::enableQueue()
{
	_allowQueueingSoundRequests = true;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void SoundUnit::disableQueue()
{
	_allowQueueingSoundRequests = false;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void SoundUnit::flushQueuedSounds()
{
	VirtualList::deleteData(_queuedSoundSourceConfigurationRequests);
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' PRIVATE STATIC METHODS
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void SoundUnit::update()
{
	if(_haveUsedSoundSources)
	{
		SoundUnit::releaseSoundSources();
	}

	if(_haveQueuedRequests)
	{
		SoundUnit::dispatchQueuedSoundSourceConfigurations();
	}

	_ticks++;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void SoundUnit::configureSoundSource
(
	const SoundSourceConfigurationRequest* soundSourceConfigurationRequest, SoundSourceEntry soundSourceEntry
)
{
	int16 i = soundSourceEntry.soundSourceIndex;
	SoundSource* soundSource = _soundSourceConfigurations[i].soundSource;

	if(!_haveUsedSoundSources)
	{
		Timer::addEventListener(Timer::getInstance(), ListenerObject::safeCast(SoundUnit::getInstance()), kEventTimerInterrupt);
	}

	_haveUsedSoundSources = true;
	bool newRequesterId = _soundSourceConfigurations[i].requesterId != soundSourceConfigurationRequest->requesterId;

	bool setSxINT =
		0 != (__SET_SxINT_FLAG & soundSourceConfigurationRequest->SxINT)
		||
		_soundSourceConfigurations[i].SxINT != soundSourceConfigurationRequest->SxINT
		||
		newRequesterId
		||
		// A waveform write stopped this sound source; it must be keyed on again
		i == _soundSourceIndexPendingRestart;

	_soundSourceIndexPendingRestart = -1;

	bool setSxEV0 =
		0 != (__SET_SxEV0_FLAG & soundSourceConfigurationRequest->SxEV1)
		||
		_soundSourceConfigurations[i].SxEV0 != soundSourceConfigurationRequest->SxEV0
		||
		newRequesterId;

	bool setSxEV1 =
		0 != (__SET_SxEV1_FLAG & soundSourceConfigurationRequest->SxEV1)
		||
		_soundSourceConfigurations[i].SxEV1 != soundSourceConfigurationRequest->SxEV1
		||
		newRequesterId;

	bool setSxSWP =
		0 != (__SET_SxSWP_FLAG & soundSourceConfigurationRequest->SxEV1)
		||
		_soundSourceConfigurations[i].SxSWP != soundSourceConfigurationRequest->SxSWP
		||
		newRequesterId;

	_soundSourceConfigurations[i].requesterId = soundSourceConfigurationRequest->requesterId;
	_soundSourceConfigurations[i].requesterSpec = soundSourceConfigurationRequest->requesterSpec;
	_soundSourceConfigurations[i].waveform = soundSourceEntry.waveform;
	_soundSourceConfigurations[i].timeout = _ticks + soundSourceConfigurationRequest->timeout;
	_soundSourceConfigurations[i].SxINT = soundSourceConfigurationRequest->SxINT;
	_soundSourceConfigurations[i].SxLRV = soundSourceConfigurationRequest->SxLRV;
	_soundSourceConfigurations[i].SxFQL = soundSourceConfigurationRequest->SxFQL;
	_soundSourceConfigurations[i].SxFQH = soundSourceConfigurationRequest->SxFQH;
	_soundSourceConfigurations[i].SxEV0 = soundSourceConfigurationRequest->SxEV0;
	_soundSourceConfigurations[i].SxEV1 = soundSourceConfigurationRequest->SxEV1;
	_soundSourceConfigurations[i].SxRAM = NULL != soundSourceEntry.waveform ? soundSourceEntry.waveform->index : 0;
	_soundSourceConfigurations[i].SxSWP = soundSourceConfigurationRequest->SxSWP;
	_soundSourceConfigurations[i].priority = soundSourceConfigurationRequest->priority;

	if(setSxEV0)
	{
		soundSource->SxEV0 = soundSourceConfigurationRequest->SxEV0;
	}
	
	if(setSxEV1)
	{
		soundSource->SxEV1 = soundSourceConfigurationRequest->SxEV1;
	}

	soundSource->SxLRV = soundSourceConfigurationRequest->SxLRV;
	soundSource->SxFQL = soundSourceConfigurationRequest->SxFQL;
	soundSource->SxFQH = soundSourceConfigurationRequest->SxFQH;

	if(setSxSWP)
	{
		soundSource->SxSWP = soundSourceConfigurationRequest->SxSWP;
	}

	soundSource->SxRAM = _soundSourceConfigurations[i].SxRAM;

	if(NULL != soundSourceConfigurationRequest->SxMOD && _modulationData != soundSourceConfigurationRequest->SxMOD)
	{
		_modulationData = soundSourceConfigurationRequest->SxMOD;

		uint8* modulationData = __MODULATION_DATA;

		for(int16 j = 0; j < __MODULATION_DATA_ENTRIES; j++)
		{
			modulationData[j << 2] = _modulationData[j];
		}
	}

	if(setSxINT)
	{
		soundSource->SxINT = soundSourceConfigurationRequest->SxINT;
	}
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static SoundSourceEntry SoundUnit::configureSoundSourceEntry
(
	int16 soundSourceIndex, uint8 priority, const WaveformData* waveFormData, Waveform* stolenWaveform
)
{
	SoundSourceEntry soundSourceEntry = {-1, NULL};

	if(NULL != waveFormData)
	{
		soundSourceEntry.waveform = SoundUnit::findWaveform(soundSourceIndex, waveFormData, priority, stolenWaveform);

		if(NULL != soundSourceEntry.waveform)
		{
			soundSourceEntry.soundSourceIndex = soundSourceIndex;
		}
	}
	else
	{
		soundSourceEntry.soundSourceIndex = soundSourceIndex;
	}

	return soundSourceEntry;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static SoundSourceEntry SoundUnit::findSoundSource
(
	uint32 requesterId, uint32 requesterSpec, uint32 soundSourceType, uint8 priority, const WaveformData* waveFormData
)
{
	// First try to find a sound source that has previously assigned to the same requesterId
	for(int16 i = 0; i < __TOTAL_SOUND_SOURCES; i++)
	{
		if(0 == (soundSourceType & _soundSourceConfigurations[i].type))
		{
			continue;
		}

		if(requesterId == _soundSourceConfigurations[i].requesterId)
		{
			return SoundUnit::configureSoundSourceEntry(i, priority, waveFormData, NULL);
		}
	}

	// Now try to find a sound source whose timeout has just expired
	for(int16 i = 0; i < __TOTAL_SOUND_SOURCES; i++)
	{
		if(0 == (soundSourceType & _soundSourceConfigurations[i].type))
		{
			continue;
		}

		if(_ticks >= _soundSourceConfigurations[i].timeout)
		{
			return SoundUnit::configureSoundSourceEntry(i, priority, waveFormData, NULL);
		}
	}

	int16 stolenSoundSourceIndex = -1;

	// Now try to find a sound source we can steal from
	for(int16 i = 0; i < __TOTAL_SOUND_SOURCES; i++)
	{
		if(0 == (soundSourceType & _soundSourceConfigurations[i].type))
		{
			continue;
		}

		if(_soundSourceConfigurations[i].requesterSpec == requesterSpec)
		{
			if(_soundSourceConfigurations[i].priority > priority)
			{
				continue;
			}
		}
		else
		{
			if(_soundSourceConfigurations[i].priority >= priority)
			{
				continue;
			}
		}

		if
		(
			0 > stolenSoundSourceIndex 
			|| 
			_soundSourceConfigurations[i].timeout < _soundSourceConfigurations[stolenSoundSourceIndex].timeout
		)
		{
			stolenSoundSourceIndex = i;
		}
	}		

	if(-1 < stolenSoundSourceIndex)
	{
		return 
			SoundUnit::configureSoundSourceEntry
			(
				stolenSoundSourceIndex, priority, waveFormData, 
				(Waveform*)_soundSourceConfigurations[stolenSoundSourceIndex].waveform
			);
	}

	return (SoundSourceEntry){-1, NULL};
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void SoundUnit::releaseSoundSources()
{
	_haveUsedSoundSources = false;

	for(int16 i = 0; i < __TOTAL_WAVEFORMS; i++)
	{
		_waveforms[i].inUse = false;
	}

	for(int16 i = 0; i < __TOTAL_SOUND_SOURCES; i++)
	{
		if(0 == _soundSourceConfigurations[i].timeout)
		{
			continue;
		}

		/// Don't change to >= since it prevents pop sounds when a new sound request
		/// arrives in during the same timer interrupt as this.
		if(_ticks > _soundSourceConfigurations[i].timeout)
		{
			_soundSourceConfigurations[i].requesterId = 0;
			_soundSourceConfigurations[i].requesterSpec = 0;
			_soundSourceConfigurations[i].timeout = 0;
			_soundSourceConfigurations[i].waveform = NULL;
			_soundSourceConfigurations[i].SxINT = 0;
			_soundSourceConfigurations[i].soundSource->SxINT = 0;
			_soundSourceConfigurations[i].priority = -1;
			continue;
		}
		else if(NULL != _soundSourceConfigurations[i].waveform)
		{
			_waveforms[_soundSourceConfigurations[i].waveform->index].inUse = true;
		}

		_haveUsedSoundSources = true;
	}
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void SoundUnit::dispatchQueuedSoundSourceConfigurations()
{
	if(isDeleted(_queuedSoundSourceConfigurationRequests) || NULL == _queuedSoundSourceConfigurationRequests->head)
	{
		return;
	}

	for(VirtualNode node = _queuedSoundSourceConfigurationRequests->head, nextNode = NULL; NULL != node; node = nextNode)
	{
		nextNode = node->next;

		SoundSourceConfigurationRequest* queuedSoundSourceConfigurationRequest = (SoundSourceConfigurationRequest*)node->data;

		SoundSourceEntry soundSourceEntry = 
			SoundUnit::findSoundSource
			(
				queuedSoundSourceConfigurationRequest->requesterId,
				queuedSoundSourceConfigurationRequest->requesterSpec,
				queuedSoundSourceConfigurationRequest->type,
				queuedSoundSourceConfigurationRequest->priority,
				queuedSoundSourceConfigurationRequest->SxRAM
			);

		if(0 <= soundSourceEntry.soundSourceIndex)
		{
			SoundUnit::configureSoundSource(queuedSoundSourceConfigurationRequest, soundSourceEntry);

			VirtualList::removeNode(_queuedSoundSourceConfigurationRequests, node);

			delete queuedSoundSourceConfigurationRequest;
		}
	}

	_haveQueuedRequests = NULL != _queuedSoundSourceConfigurationRequests->head;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void SoundUnit::registerQueuedSoundSourceConfigurationRequest(const SoundSourceConfigurationRequest* soundSourceConfigurationRequest)
{
	if(NULL == soundSourceConfigurationRequest || isDeleted(_queuedSoundSourceConfigurationRequests))
	{
		return;
	}

	_haveQueuedRequests = true;

	SoundSourceConfigurationRequest* queuedSoundSourceConfigurationRequest = new SoundSourceConfigurationRequest;
	*queuedSoundSourceConfigurationRequest = *soundSourceConfigurationRequest;

	VirtualList::pushBack(_queuedSoundSourceConfigurationRequests, queuedSoundSourceConfigurationRequest);

}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static Waveform* SoundUnit::findWaveform
(
	int16 soundSourceIndex, const WaveformData* waveFormData, uint8 priority, Waveform* stolenWaveform
)
{
	if(NULL == waveFormData)
	{
		return NULL;
	}

	for(int16 i = 0; i < __TOTAL_WAVEFORMS; i++)
	{
		if(NULL != _waveforms[i].data && waveFormData->crc == _waveforms[i].crc)
		{
			_waveforms[i].inUse = true;
			return &_waveforms[i];
		}
	}

	// Prefer empty slots to keep cached waveforms around as long as possible
	for(int16 i = 0; i < __TOTAL_WAVEFORMS; i++)
	{
		if(NULL == _waveforms[i].data)
		{
			SoundUnit::setWaveform(&_waveforms[i], waveFormData, soundSourceIndex);
			return &_waveforms[i];
		}
	}

	for(int16 i = 0; i < __TOTAL_WAVEFORMS; i++)
	{
		if(!_waveforms[i].inUse)
		{
			SoundUnit::setWaveform(&_waveforms[i], waveFormData, soundSourceIndex);
			return &_waveforms[i];
		}
	}

	// Try to steal a waveform
	if(NULL != stolenWaveform)
	{
		for(int16 i = 0; i < __TOTAL_POTENTIAL_NORMAL_CHANNELS; i++)
		{
			if(stolenWaveform == _soundSourceConfigurations[i].waveform)
			{
				if(_soundSourceConfigurations[i].priority >= priority)
				{
					stolenWaveform = NULL;
					break;
				}
			}
		}
	}

	if(NULL != stolenWaveform)
	{
		SoundUnit::setWaveform(stolenWaveform, waveFormData, soundSourceIndex);
		return stolenWaveform;
	}

	return NULL;
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

static void SoundUnit::setWaveform(Waveform* waveform, const WaveformData* waveFormData, int16 soundSourceIndex)
{
	if(NULL != waveform && NULL != waveFormData)
	{
		waveform->inUse = true;
		waveform->data = waveFormData->data;
		waveform->crc = waveFormData->crc;

		// Disable interrupts to make the following as soon as possible
		Hardware::suspendInterrupts();

		// Must stop all sound sources before writing the waveforms
		__SSTOP = 0x01;

		// Set the wave data
		for(uint32 i = 0; i < 32; i++)
		{
			waveform->wave[(i << 2)] = (uint8)waveform->data[i];
		}

		for(int16 i = 0; i < __TOTAL_SOUND_SOURCES; i++)
		{
			if(i == soundSourceIndex)
			{
				continue;
			}

			if(0 < _soundSourceConfigurations[i].timeout && 0 != (0x80 & _soundSourceConfigurations[i].SxINT))
			{
				_soundSourceConfigurations[i].soundSource->SxINT = _soundSourceConfigurations[i].SxINT;
			}
		}

		_soundSourceIndexPendingRestart = soundSourceIndex;

		// Turn back interrupts on
		Hardware::resumeInterrupts();
	}
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
// CLASS' PRIVATE METHODS
//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

void SoundUnit::constructor()
{
	// Always explicitly call the base's constructor 
	Base::constructor();
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

void SoundUnit::destructor()
{
	if(!isDeleted(_queuedSoundSourceConfigurationRequests))
	{
		VirtualList::deleteData(_queuedSoundSourceConfigurationRequests);
		delete _queuedSoundSourceConfigurationRequests;
		_queuedSoundSourceConfigurationRequests = NULL;
	}

	// Always explicitly call the base's destructor 
	Base::destructor();
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————

bool SoundUnit::onEvent(ListenerObject eventFirer, uint16 eventCode)
{
	switch(eventCode)
	{
		case kEventTimerInterrupt:
		{
			SoundUnit::update();

			return _haveUsedSoundSources;
		}
	}

	return Base::onEvent(this, eventFirer, eventCode);
}

//——————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————————
