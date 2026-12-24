#include <Windows.h>
#include <Psapi.h>
#include <stdio.h>
#include <string>
#include <vector>
#include "safetyhook.hpp"
#include "steam_api.h"
#include "diagnostics.h"
#ifdef MOD_ACHIEVEMENTS_DEBUG_BRIDGE
#include "bridge.h"
#endif

#define M_ENABLE_ACHIEVEMENTS 1
#define M_ENABLE_LEADERBOARDS 0 // For now disabled as if enabling it while unfinished crashes the game

/* GameEnv feature set flags */
enum EGameEnvCapabilities
{
	FULL_GAME_LICENSE = 1,
	ENABLE_ACHIEVEMENTS = 2,
	DISABLE_PLAYER_NAME_CUSTOMIZATION_IN_MULTIPLAYER_OPTIONS = 4,
	ENABLE_LEADERBOARDS = 8,
	ENABLE_XBOX_LIVE = 16,
	ENABLE_INGAME_ACHIEVEMENTS_VIEWING = 32,
	ENABLE_VOICE_OPTIONS = 64,
	ENABLE_RANKED_OR_NOT = 128,
	DISABLE_DEFAULT_PROFILE_SAVING = 256,
	ENABLE_WORKSHOP = 512,
	ENABLE_LEADERBOARD_PLAYER_DETAILS = 1024,
	ENABLE_GAME_INVITES = 2048,
	ENABLE_VOICE_CHAT = 4096,
	ENABLE_UNSECURED_SESSIONS = 8192
};

// Required to support Serious Sam 4, for Steam calls, for UserStats and LeaderboardStats getters
constexpr bool g_bSam4 = true;
// Serious Sam: Siberian Mayhem ships its own pair of executables (SamSM / SamSM_Unrestricted)
// and keeps the Sam4 code layout, so g_bSam4 stays true for it as well.
bool g_bUnrestricted = false;
// Dry run: achievement awards are logged instead of being sent to Steam
bool g_bDryRun = false;
char g_szExeName[MAX_PATH] = "";
char g_szIniPath[MAX_PATH] = "";
char g_szLogPath[MAX_PATH] = "";
ULONGLONG g_StartTick = 0;
int g_iCheatPatches = 0;
void* g_pGameEnvSteam = nullptr;
// Unrestricted can skip CGameEnvSteam::Initialize's Steam part, so track how far it got
bool g_bInitializeEntered = false;
bool g_bInitializeMidFired = false;
void* g_pInitializeAddress = nullptr;
void* g_pAchievementVtbl = nullptr;
inline ISteamUtils* GetSteamUtils()
{
	// SteamAPI_SteamUtils_v010 or SteamUtils
	static HMODULE hSteam = GetModuleHandle( "steam_api64.dll" );
	static ISteamUtils* ( *SteamUtilsFn )() = ( decltype( SteamUtilsFn ) )GetProcAddress( hSteam, "SteamAPI_SteamUtils_v010" );
	if ( !SteamUtilsFn )
		SteamUtilsFn = ( decltype( SteamUtilsFn ) )GetProcAddress( hSteam, "SteamUtils" );
	if ( !SteamUtilsFn )
		return NULL;
	return SteamUtilsFn();
}
inline ISteamUserStats* GetSteamUserStats()
{
	// SteamAPI_SteamUserStats_v012 or SteamUserStats
	static HMODULE hSteam = GetModuleHandle( "steam_api64.dll" );
	static ISteamUserStats* ( *SteamUserStatsFn )() = ( decltype( SteamUserStatsFn ) )GetProcAddress( hSteam, "SteamAPI_SteamUserStats_v012" );
	if ( !SteamUserStatsFn ) 
		SteamUserStatsFn = ( decltype( SteamUserStatsFn ) )GetProcAddress( hSteam, "SteamUserStats" );
	if ( !SteamUserStatsFn )
		return NULL;
	return SteamUserStatsFn();
}

// Serious Engine 3 uses the same console logging system as Serious Engine 2
#define FMT_INT32(x)	0xABCD0003u, (int32)(x)
#define FMT_UINT32(x)	0xABCD0004u, (uint32)(x)
#define FMT_INT64(x)	0xABCD0005u, (int64)(x)
#define FMT_UINT64(x)	0xABCD0006u, (uint64)(x)
#define FMT_FLOAT(x)	0xABCD0007u, (double)(x)
#define FMT_STRING(x)	0xABCD0009u, (const char*)(x)
#define FMT_WSTRING(x)	0xABCD000Au, (const wchar_t*)(x)
#define FMT_POINTER(x)	0xABCD000Bu, (void*)(x)

namespace SeriousEngine
{
	void (*SeriousEngine_conPrintF)(unsigned int severity, const char* format, ...) = NULL;
}
#define conPrintF( severity, format, ... )	SeriousEngine_conPrintF( severity, format, __VA_ARGS__ )
#define conErrorF( format, ... )			conPrintF( 32, format, __VA_ARGS__ )
#define conWarningF( format, ... )			conPrintF( 16, format, __VA_ARGS__ )
#define conDebugF( format, ... )			conPrintF( 8, format, __VA_ARGS__ )
#define conInfoF( format, ... )				conPrintF( 4, format, __VA_ARGS__ )
#define conLogF( format, ... )				conPrintF( 1, format, __VA_ARGS__ )

// Allows us to create the stupid achievement icons without having to do a ton of shit
class CSmartObject* (*CreateAchievementIcon)(int iIndex) = NULL;


// We need to use the same malloc and heap as the game
void* (__fastcall* mem_alloc)(size_t size) = NULL;
void (__cdecl* mem_free)(void* ptr) = NULL;

struct CString;
CString* (*ConstructEngineString)( CString*, const char* ) = nullptr;
void (*DestroyEngineString)( CString* ) = nullptr;

struct CString
{
	const char* m_pString;

	explicit CString( const char* text = "" )
	{
		ConstructEngineString( this, text );
	}

	CString( const CString& other ) : CString( other.m_pString ) {}
	~CString()
	{
		DestroyEngineString( this );
	}

	operator const char*() const { return m_pString; }
	CString& operator=( const char* text )
	{
		if ( m_pString != text )
		{
			CString replacement( text ? text : "" );
			std::swap( m_pString, replacement.m_pString );
		}
		return *this;
	}

	CString& operator=( const CString& other )
	{
		return *this = other.m_pString;
	}
};

template <typename T>
struct CStaticStackArray4
{
	T* m_pElements;
	int m_Count;
	int m_Capacity;

	CStaticStackArray4()
	{
		m_pElements = NULL;
		m_Count = 0;
		m_Capacity = 0;
	}

	~CStaticStackArray4()
	{
		for ( int i = m_Count - 1; i >= 0; i-- )
			m_pElements[i].~T();

		m_Count = 0;
		if ( m_pElements )
			mem_free( (void*)m_pElements );
	}

	void Resize( int nNewCapacity )
	{
		T* pNewElements = static_cast<T*>(mem_alloc( sizeof( T ) * nNewCapacity ));

		int nCount = min( m_Count, nNewCapacity );
		for ( int i = 0; i < nCount; i++ )
		{
			T* pDst = &pNewElements[i];
			T* pSrc = &m_pElements[i];

			new (pDst) T();
			*pDst = *pSrc;
		}

		for ( int i = m_Count - 1; i >= 0; i-- )
			m_pElements[i].~T();
		mem_free( (void*)m_pElements );

		m_pElements = pNewElements;
		m_Capacity = nNewCapacity;
	}

	T* Push()
	{
		if ( m_Count + 1 > m_Capacity )
			Resize( m_Capacity + max( 16, m_Capacity / 5 ) );
		return new (&m_pElements[m_Count++]) T();
	}
};

template <typename T>
struct CStaticStackArray
{
	T* m_pElements;
	int m_Count;
	int m_Capacity;
	int m_GrowSize;

	CStaticStackArray( int nGrowSize = 16 )
	{
		m_pElements = NULL;
		m_Count = 0;
		m_Capacity = 0;
		m_GrowSize = nGrowSize;
	}

	~CStaticStackArray()
	{
		for ( int i = m_Count - 1; i >= 0; i-- )
			m_pElements[i].~T();

		m_Count = 0;
		if ( m_pElements )
			mem_free( (void*)m_pElements );
	}

	void Resize( int nNewCapacity )
	{
		T* pNewElements = static_cast<T*>( mem_alloc( sizeof( T ) * nNewCapacity ) );

		int nCount = min( m_Count, nNewCapacity );
		for ( int i = 0; i < nCount; i++ )
		{
			T* pDst = &pNewElements[i];
			T* pSrc = &m_pElements[i];

			new ( pDst ) T();
			*pDst = *pSrc;
		}

		for ( int i = m_Count - 1; i >= 0; i-- )
			m_pElements[i].~T();
		mem_free( (void*)m_pElements );

		m_pElements = pNewElements;
		m_Capacity = nNewCapacity;
	}

	T* Push()
	{
		if ( m_Count + 1 > m_Capacity )
			Resize( !g_bSam4
				? m_GrowSize * ( m_Count / m_GrowSize + 1 )
				: m_Capacity + max( 16, m_Capacity / 5 ) );
		return new ( &m_pElements[ m_Count++ ] ) T();
	}

	inline CStaticStackArray4< T >* AsSam4()
	{
		return reinterpret_cast< CStaticStackArray4< T >* >( this );
	}
};

class CSmartObject
{
public:
	virtual ~CSmartObject();
	virtual void OnScriptEventRegistered();
	virtual void pure_unk1();
	virtual CSmartObject* AcquireReplacement();
	virtual bool IsProxyHostOnly();
	virtual void ResolveProxyHost();
	virtual bool IsReplacementReady();

public:
	inline static void Release( CSmartObject*& obj )
	{
		CSmartObject* pobj = obj;
		obj = NULL;
		if ( pobj )
			pobj->RemRef( obj );
	}

	void AddRef()
	{
		InterlockedIncrement( &m_nRefCount );
	}
	void RemRef( const void* p )
	{
		if ( InterlockedExchangeAdd( &m_nRefCount, -1 ) <= 1 )
			AcquireReplacement();
	}

public:
	unsigned int m_unFlags;
	volatile long m_nRefCount;
};

struct AchievementEntry_t
{
	CString name;
	bool unlocked = false;
	bool hidden = false;
	char __pad[6];
	CSmartObject* icon = NULL;
	CString displayname;
	CString description;

	AchievementEntry_t()
	{
		ZeroMemory( __pad, sizeof( __pad ) );
		unlocked = false;
		hidden = false;
		icon = NULL;
	}
};
struct CAchievementInfo
{
	uint64_t reserved0 = 0;
	CString name;
	uint32_t unlocked = 0;
	uint32_t reserved1 = 0;
	CSmartObject* icon = nullptr;
	CString displayname;
	CString description;
};
static_assert( sizeof( CAchievementInfo ) == 0x30 );
static_assert( offsetof( CAchievementInfo, unlocked ) == 0x10 );

class CAchievementStats
{
public:
	CAchievementStats()
		: m_StatsReceivedCallback( this, &CAchievementStats::OnStatsReceivedCallback )
		, m_StatsStoredCallback( this, &CAchievementStats::OnStatsStoredCallback )
		, m_AchievementStoredCallback( this, &CAchievementStats::OnAchievementStoredCallback )
		, m_GameID( GetSteamUtils() ? GetSteamUtils()->GetAppID() : 0 )
	{
		m_bStatsAvailable = false;
		m_pSteamUserStats = GetSteamUserStats();

		if ( !g_bSam4 ) SamFusion.m_Achievements = decltype( SamFusion.m_Achievements )();
		else
		{
			new ( &Sam4.m_Achievements ) CStaticStackArray4< AchievementEntry_t >();
			Sam4.dword98 = 0;
			Sam4.m_bAchievementsEnabled = m_pSteamUserStats != nullptr;
		}
	}

	void Populate()
	{
		if ( !m_pSteamUserStats )
			return;

		// Emulate whatever Serious Engine does
		for ( uint32 i = 0; i < m_pSteamUserStats->GetNumAchievements(); i++ )
		{
			const char* pszName = m_pSteamUserStats->GetAchievementName( i );
			if ( !pszName || !*pszName )
				continue;

			// Siberian Mayhem's Steam schema lists every achievement twice, so the raw
			// enumeration holds 102 names for 51 achievements. Keeping both copies makes
			// the engine think a different number of achievements is left, which the Lua
			// "HeroAchievement" script misreads (it awards "Hero" when exactly one is left).
			bool bAlreadyListed = false;
			for ( int j = 0; j < GetAchievementCount(); j++ )
				if ( _stricmp( GetAchievement( j ).name, pszName ) == 0 ) { bAlreadyListed = true; break; }
			if ( bAlreadyListed )
				continue;

			AchievementEntry_t* pEntry = NULL;
			if ( !g_bSam4 )	pEntry = SamFusion.m_Achievements.Push();
			else			pEntry = Sam4.m_Achievements.Push();
			pEntry->name = pszName;

			// If we don't check for an unlocked, it can cause some achievements to be count as unlocked?
			if ( m_pSteamUserStats->GetAchievement( pEntry->name, &pEntry->unlocked ) )
			{
				pEntry->hidden = pEntry->unlocked ? false : (_stricmp( m_pSteamUserStats->GetAchievementDisplayAttribute( pEntry->name, "hidden" ), "1" ) == 0);
				pEntry->displayname = m_pSteamUserStats->GetAchievementDisplayAttribute( pEntry->name, "name" );
				pEntry->description = m_pSteamUserStats->GetAchievementDisplayAttribute( pEntry->name, "desc" );

				/*int iIndex = m_pSteamUserStats->GetAchievementIcon( pszName );
				CSmartObject* pObj = iIndex && CreateAchievementIcon ? CreateAchievementIcon( iIndex ) : nullptr;
				if ( pObj ) pObj->AddRef();
				pEntry->icon = pObj;*/
			}
		}
		m_pSteamUserStats->RequestCurrentStats();
	}

	int CountUnique()
	{
		const int iTotal = GetAchievementCount();
		int iUnique = 0;
		for ( int i = 0; i < iTotal; i++ )
		{
			bool bSeen = false;
			for ( int j = 0; j < i; j++ )
				if ( _stricmp( GetAchievement( j ).name, GetAchievement( i ).name ) == 0 ) { bSeen = true; break; }
			if ( !bSeen )
				iUnique++;
		}
		return iUnique;
	}

	int CountUnlockedUnique()
	{
		const int iTotal = GetAchievementCount();
		int iUnique = 0;
		for ( int i = 0; i < iTotal; i++ )
		{
			if ( !GetAchievement( i ).unlocked )
				continue;
			bool bSeen = false;
			for ( int j = 0; j < i; j++ )
				if ( _stricmp( GetAchievement( j ).name, GetAchievement( i ).name ) == 0 ) { bSeen = true; break; }
			if ( !bSeen )
				iUnique++;
		}
		return iUnique;
	}

	// HeroAchievement.lua hands out "Hero" (half of the achievements) and "Hero02" (all of them)
	// on the engine's "achievements left" list alone, so check the real progress as well
	bool MetaProgressMatches( const char* pchName )
	{
		if ( _stricmp( pchName, "Hero" ) == 0 )
			return CountUnlockedUnique() * 2 >= CountUnique();
		if ( _stricmp( pchName, "Hero02" ) == 0 )
			return CountUnlockedUnique() >= CountUnique();
		return true;
	}

public: // Virtual functions
	virtual ~CAchievementStats() {}

	virtual void AwardAchievement( const char* pchName )
	{
		if ( !m_pSteamUserStats )
			return;

		AchievementEntry_t* pAchievement = NULL;
		for ( int i = 0; i < GetAchievementCount(); i++ )
			if ( _stricmp( GetAchievement( i ).name, pchName ) == 0 )
				pAchievement = &GetAchievement( i );

		if ( !pAchievement )
		{
			Diagnostics::addEvent( "award rejected, name not in the Steam table: %s", pchName );
			SeriousEngine::conErrorF( "Trying to award unregistered Steam achievement \"%1\"!\n", FMT_STRING( pchName ) );
			return;
		}

		if ( !MetaProgressMatches( pchName ) )
		{
			Diagnostics::addEvent( "award refused by the progress guard: %s", pchName );
			SeriousEngine::conLogF( "Refused achievement \"%1\": only %2 achievements of %3 unlocked.\n",
				FMT_STRING( pchName ), FMT_INT32( CountUnlockedUnique() ), FMT_INT32( CountUnique() ) );
			return;
		}

		if ( g_bDryRun )
		{
			Diagnostics::addEvent( "award (dry run, nothing sent to Steam): %s", pchName );
			return;
		}

		if ( !pAchievement->unlocked )
		{
			if ( m_pSteamUserStats->SetAchievement( pAchievement->name ) )
			{
				Diagnostics::addEvent( "awarded: %s", pchName );
				pAchievement->unlocked = 1;
				CSmartObject::Release( pAchievement->icon );
				SetDWORD98( 1 );
			}
			else
			{
				Diagnostics::addEvent( "award failed (Steam refused): %s", pchName );
				SeriousEngine::conLogF( "Error awarding Steam achievement \"%1\"!\n", FMT_STRING( pchName ) );
			}
		}
	}

public: // Steam callbacks
	STEAM_CALLBACK( CAchievementStats, OnStatsReceivedCallback, UserStatsReceived_t, m_StatsReceivedCallback )
	{
		if ( m_GameID.ToUint64() != pParam->m_nGameID )
			return;

		if ( pParam->m_eResult != k_EResultOK )
		{
			SeriousEngine::conErrorF( "Requesting stats from Steam failed: %1\n", FMT_INT32( pParam->m_eResult ) );
			return;
		}

		if ( !m_pSteamUserStats )
			return;

		for ( int i = 0; i < GetAchievementCount(); i++ )
		{
			AchievementEntry_t* pAchievement = &GetAchievement( i );
			if ( m_pSteamUserStats->GetAchievement( pAchievement->name, &pAchievement->unlocked ) )
			{
				pAchievement->displayname = m_pSteamUserStats->GetAchievementDisplayAttribute( pAchievement->name, "name" );
				pAchievement->hidden = ( _stricmp( m_pSteamUserStats->GetAchievementDisplayAttribute( pAchievement->name, "hidden" ), "1" ) == 0 );
				if ( !pAchievement->hidden || pAchievement->unlocked )
					pAchievement->description = m_pSteamUserStats->GetAchievementDisplayAttribute( pAchievement->name, "desc" );
			}
		}

		m_bStatsAvailable = true;
	}
	STEAM_CALLBACK( CAchievementStats, OnStatsStoredCallback, UserStatsStored_t, m_StatsStoredCallback )
	{ /* empty */ }
	STEAM_CALLBACK( CAchievementStats, OnAchievementStoredCallback, UserAchievementStored_t, m_AchievementStoredCallback )
	{ /* empty */ }

public: // Variables
	CGameID m_GameID;
	bool m_bStatsAvailable;
	BYTE gap71[7];
	ISteamUserStats* m_pSteamUserStats;
	union {
		struct {
			CStaticStackArray<AchievementEntry_t> m_Achievements;
			DWORD dword98;
			DWORD m_bAchievementsEnabled;
		} SamFusion;
		struct {
			CStaticStackArray4<AchievementEntry_t> m_Achievements;
			DWORD dword98;
			DWORD m_bAchievementsEnabled;
		} Sam4;
	};

public: // Helpers
	inline bool BAchievementsEnabled()
	{
		return !g_bSam4	? SamFusion.m_bAchievementsEnabled
						: Sam4.m_bAchievementsEnabled;
	}
	inline void SetDWORD98( DWORD val )
	{
		if ( !g_bSam4 )	SamFusion.dword98 = val;
		else			Sam4.dword98 = val;
	}
	inline int GetAchievementCount()
	{
		return !g_bSam4	? SamFusion.m_Achievements.m_Count
						: Sam4.m_Achievements.m_Count;
	}
	inline AchievementEntry_t& GetAchievement( int i )
	{
		return !g_bSam4 ? SamFusion.m_Achievements.m_pElements[i]
						: Sam4.m_Achievements.m_pElements[i];
	}
};

struct CUserStats
{
	CAchievementStats m_AchievementStats;

	CUserStats( bool bPopulate = false )
	{
		if ( bPopulate )
			m_AchievementStats.Populate();
	}

	bool DoesAchievementExist( char const* pszAchievementName )
	{
		for ( int i = 0; i < m_AchievementStats.GetAchievementCount(); i++ )
			if ( _stricmp( m_AchievementStats.GetAchievement( i ).name, pszAchievementName ) == 0 )
				return true;
		return false;
	}

	void SetAchievementProgress( char const* pszAchievementName, int nCurProgress, int nMaxProgress )
	{
		if ( !g_bDryRun && m_AchievementStats.BAchievementsEnabled() && m_AchievementStats.m_pSteamUserStats )
			m_AchievementStats.m_pSteamUserStats->IndicateAchievementProgress( pszAchievementName, nCurProgress, nMaxProgress );
	}

	void GetAchievementInfos( CStaticStackArray<CAchievementInfo>* pArray )
	{
		if ( !m_AchievementStats.m_pSteamUserStats )
			return;
		
		for ( int i = 0; i < m_AchievementStats.GetAchievementCount(); i++ )
		{
			AchievementEntry_t* pEntry = &m_AchievementStats.GetAchievement( i );
			bool alreadyListed = false;
			for ( int earlier = 0; earlier < i; ++earlier )
			{
				if ( _stricmp( pEntry->name, m_AchievementStats.GetAchievement( earlier ).name ) == 0 )
				{
					alreadyListed = true;
					break;
				}
			}
			if ( alreadyListed )
				continue;

			CAchievementInfo* pInfo = NULL;
			if ( !g_bSam4 )	pInfo = pArray->Push();
			else			pInfo = pArray->AsSam4()->Push();

			pInfo->name = pEntry->name;
			pInfo->unlocked = pEntry->unlocked;

			if ( pEntry->icon && (pEntry->icon->m_unFlags & 1) != 0 )
				pEntry->icon->IsProxyHostOnly(); // this can't be anything else, so why is this here?
			if ( !pEntry->icon )
			{
				int iIndex = m_AchievementStats.m_pSteamUserStats->GetAchievementIcon( pEntry->name );

				CSmartObject* pObj = iIndex && CreateAchievementIcon ? CreateAchievementIcon( iIndex ) : nullptr;

				// I could simplify this into an operator like Serious Engine does
				CSmartObject* pPrevObj = pEntry->icon;
				if ( pObj ) pObj->AddRef();
				pEntry->icon = pObj;
				if ( pPrevObj ) pPrevObj->RemRef( &pEntry->icon );
			}

			CSmartObject* pPrevInfoObj = pInfo->icon;
			if ( pEntry->icon ) pEntry->icon->AddRef();
			pInfo->icon = pEntry->icon;
			if ( pPrevInfoObj ) pPrevInfoObj->RemRef( &pInfo->icon );

			pInfo->displayname = pEntry->displayname;
			if ( !pEntry->hidden || pEntry->unlocked )
				pInfo->description = pEntry->description;
		}
	}
};

struct CLeaderboardStats
{
	CLeaderboardStats( bool bPopulate = false )
	{

	}
};

struct CUserIndex
{
	int a;
	int b;
};

struct CGameEnvSteam
{
	BYTE gap0[8];
	UINT64 qword8;
	BYTE gap10[376];
	union {
		struct {
			BYTE gap188[24];
			CUserStats* m_pUserStats;
			CLeaderboardStats* m_pLeaderboardStats;
			void* m_LobbyStuff;
		} SamFusion;
		struct {
			CUserStats* m_pUserStats;
			CLeaderboardStats* m_pLeaderboardStats;
			void* m_LobbyStuff;
		} Sam4;
	};

	inline CUserStats* GetUserStats()
	{
		return !g_bSam4	? SamFusion.m_pUserStats
						: Sam4.m_pUserStats;
	}
	inline void SetUserStats( CUserStats* pnew )
	{
		if ( !g_bSam4 )	SamFusion.m_pUserStats = pnew;
		else			Sam4.m_pUserStats = pnew;
	}

	inline CLeaderboardStats* GetLeaderboardStats()
	{
		return !g_bSam4 ? SamFusion.m_pLeaderboardStats
						: Sam4.m_pLeaderboardStats;
	}
	inline void SetLeaderboardStats( CLeaderboardStats* pnew )
	{
		if ( !g_bSam4 )	SamFusion.m_pLeaderboardStats = pnew;
		else			Sam4.m_pLeaderboardStats = pnew;
	}

	void MakeSureStatsExist( bool bPopulate = true )
	{
		if ( !GetUserStats() && M_ENABLE_ACHIEVEMENTS )
		{
			SetUserStats( (CUserStats*)mem_alloc( sizeof( CUserStats ) ) );
			new ( GetUserStats() ) CUserStats( bPopulate );
		}
		if ( !GetLeaderboardStats() && M_ENABLE_LEADERBOARDS )
		{
			SetLeaderboardStats( (CLeaderboardStats*)mem_alloc( sizeof( CLeaderboardStats ) ) );
			new ( GetLeaderboardStats() ) CLeaderboardStats( bPopulate );
		}
	}
};

SafetyHookMid CGameEnvSteam_InititalizeMidHook;
void CGameEnvSteam_InititalizeMidHookFn( SafetyHookContext& ctx )
{
	// mov [rbx+1A0h], rax / mov [rdi+190h], rax
	// rbx / rdi = CGameEnvSteam*
	CGameEnvSteam* p = reinterpret_cast<CGameEnvSteam*>( !g_bSam4 ? ctx.rbx : ctx.rdi );
	g_pGameEnvSteam = p;
	g_bInitializeMidFired = true;


	p->MakeSureStatsExist();
	Diagnostics::logLine( "CGameEnvSteam::Initialize reached, userStats=%p", (void*)p->GetUserStats() );
}

// Unrestricted leaves CGameEnvSteam::Initialize before the mid hook above, so all we do here
// is remember the pointer the engine passes in rcx; the stats object is built on demand from
// the bridge (calling engine code from the init path crashes the game).
#ifdef MOD_ACHIEVEMENTS_DEBUG_BRIDGE
void StartDeveloperBridge();
#endif

SafetyHookMid CGameEnvSteam_InitializeHook;
void CGameEnvSteam_InitializeHookFn( SafetyHookContext& ctx )
{
	g_bInitializeEntered = true;
	g_pGameEnvSteam = reinterpret_cast< CGameEnvSteam* >( ctx.rcx );
	Diagnostics::logLineOnce( "init-entry", "CGameEnvSteam::Initialize entered, this=%p", (void*)ctx.rcx );
#ifdef MOD_ACHIEVEMENTS_DEBUG_BRIDGE
	static const bool started = ( StartDeveloperBridge(), true );
#endif
}

SafetyHookInline CGameInfo_GetAchievementsStatusHook;
int CGameInfo_GetAchievementsStatusHookFn( void* gameInfo )
{
	const int status = CGameInfo_GetAchievementsStatusHook.call< int >( gameInfo );
	return status == 1 ? 0 : status;
}

void ObserveVanillaAward( CGameEnvSteam*, const CUserIndex&, const char* name )
{
	Diagnostics::addEvent( "vanilla award (dry run): %s", name ? name : "" );
}

int (*Original_GetCapabilities)( CGameEnvSteam* thisptr );
int GetCapabilities( CGameEnvSteam* thisptr )
{
	// Calling original function, so we add-on instead of replace 
	// (causing leaderboards to break on non-modded, when it's not implemented)
	int caps = Original_GetCapabilities( thisptr );
	/*DISABLE_PLAYER_NAME_CUSTOMIZATION_IN_MULTIPLAYER_OPTIONS
		| ENABLE_INGAME_ACHIEVEMENTS_VIEWING
		| ENABLE_VOICE_OPTIONS
		| ENABLE_WORKSHOP
		| ENABLE_LEADERBOARD_PLAYER_DETAILS
		| ENABLE_VOICE_CHAT
		| ENABLE_UNSECURED_SESSIONS;*/

	// internal has ENABLE_INGAME_ACHIEVEMENTS_VIEWING disabled, for what reason?
	if ( M_ENABLE_ACHIEVEMENTS )
		caps |= ENABLE_ACHIEVEMENTS | ENABLE_INGAME_ACHIEVEMENTS_VIEWING;
	if ( M_ENABLE_LEADERBOARDS )
		caps |= ENABLE_LEADERBOARDS | ENABLE_LEADERBOARD_PLAYER_DETAILS;

	return caps;
}

void UserAwardAchievement( CGameEnvSteam* thisptr, CUserIndex const& iUser, char const* pszAchievementName )
{
	if ( iUser.a ) return;

	if ( thisptr->GetUserStats() )
		thisptr->GetUserStats()->m_AchievementStats.AwardAchievement( pszAchievementName );
}

void UserSetAchievementProgress( CGameEnvSteam* thisptr, CUserIndex const& iUser, char const* pszAchievementName, int nCurProgress, int nMaxProgress )
{
	if ( iUser.a ) return;

	if ( thisptr->GetUserStats() )
		thisptr->GetUserStats()->SetAchievementProgress( pszAchievementName, nCurProgress, nMaxProgress );
}

void UserGetAchievementInfos( CGameEnvSteam* thisptr, CUserIndex const& iUser, CStaticStackArray<CAchievementInfo>* pArray )
{
	if ( iUser.a ) return;

	// Unrestricted skips the achievement path, so the engine can call this before the stats
	// object exists - dereferencing it there is a crash, not a missing list.
	CUserStats* pStats = thisptr ? thisptr->GetUserStats() : NULL;
	if ( !pStats || !pArray )
	{
		Diagnostics::logLineOnce( "UserGetAchievementInfos", "UserGetAchievementInfos called before stats exist, returning empty list" );
		return;
	}

	pStats->GetAchievementInfos( pArray );
	Diagnostics::logLineOnce( "menu-achievements", "Native achievement list populated: %d rows", pArray->AsSam4()->m_Count );
}

bool RecognizeAchievementName( CGameEnvSteam* thisptr, char const* pszAchievementName )
{
	// Same as above: the vanilla game got its stats object earlier than Unrestricted does.
	CUserStats* pStats = thisptr ? thisptr->GetUserStats() : NULL;
	if ( !pStats || !pszAchievementName )
	{
		Diagnostics::logLineOnce( "RecognizeAchievementName", "RecognizeAchievementName called before stats exist, returning false" );
		return false;
	}

	return pStats->DoesAchievementExist( pszAchievementName );
}

// Helpers
void* FindSignature( const char* pszmodule, const char* pszsignature )
{
	#define INRANGE(x, a, b) (x >= a && x <= b)
	#define getBits(x) (INRANGE((x & (~0x20)), 'A', 'F') ? ((x & (~0x20)) - 'A' + 0xa) : (INRANGE(x, '0', '9') ? x - '0' : 0))
	#define getByte(x) (getBits(x[0]) << 4 | getBits(x[1]))

	MODULEINFO modInfo;
	GetModuleInformation( GetCurrentProcess(), GetModuleHandleA( pszmodule ), &modInfo, sizeof( MODULEINFO ) );
	uintptr_t startAddress = (uintptr_t)modInfo.lpBaseOfDll;
	uintptr_t endAddress = startAddress + modInfo.SizeOfImage;
	const char* pat = pszsignature;
	uintptr_t firstMatch = 0;
	for ( uintptr_t pCur = startAddress; pCur < endAddress; pCur++ ) {
		if ( !*pat )
			return (void*)firstMatch;
		if ( *(PBYTE)pat == '\?' || *(BYTE*)pCur == getByte( pat ) ) {
			if ( !firstMatch )
				firstMatch = pCur;
			if ( !pat[2] )
				return (void*)firstMatch;
			if ( *(PWORD)pat == '\?\?' || *(PBYTE)pat != '\?' )
				pat += 3;
			else
				pat += 2; // one ?
		}
		else {
			pat = pszsignature;
			firstMatch = 0;
		}
	}
	return NULL;
}

std::vector<void*> FindAllFromSignature( const char* pszmodule, const char* pszsignature )
{
	#define INRANGE(x, a, b) (x >= a && x <= b)
	#define getBits(x) (INRANGE((x & (~0x20)), 'A', 'F') ? ((x & (~0x20)) - 'A' + 0xa) : (INRANGE(x, '0', '9') ? x - '0' : 0))
	#define getByte(x) (getBits(x[0]) << 4 | getBits(x[1]))

	// bad code but its not supposed to be amazing dont bother
	std::vector<void*> addrMatches;

	MODULEINFO modInfo;
	GetModuleInformation( GetCurrentProcess(), GetModuleHandleA( pszmodule ), &modInfo, sizeof( MODULEINFO ) );
	uintptr_t startAddress = (uintptr_t)modInfo.lpBaseOfDll;
	uintptr_t endAddress = startAddress + modInfo.SizeOfImage;
	const char* pat = pszsignature;
	uintptr_t firstMatch = 0;
	for ( uintptr_t pCur = startAddress; pCur < endAddress; pCur++ ) {
		if ( !*pat )
		{
			addrMatches.push_back( (void*)firstMatch );
			firstMatch = 0;
			pat = pszsignature;
			continue;
		}
		if ( *(PBYTE)pat == '\?' || *(BYTE*)pCur == getByte( pat ) ) {
			if ( !firstMatch )
				firstMatch = pCur;
			if ( !pat[2] )
			{
				addrMatches.push_back( (void*)firstMatch );
				firstMatch = 0;
				pat = pszsignature;
				continue;
			}
			if ( *(PWORD)pat == '\?\?' || *(PBYTE)pat != '\?' )
				pat += 3;
			else
				pat += 2; // one ?
		}
		else {
			pat = pszsignature;
			firstMatch = 0;
		}
	}
	return addrMatches;
}

void* FindPointer( const char* pszmodule, void* pointer )
{
	if ( !pointer )
		return NULL;

	MODULEINFO modInfo;
	GetModuleInformation( GetCurrentProcess(), GetModuleHandleA( pszmodule ), &modInfo, sizeof( MODULEINFO ) );
	uintptr_t startAddress = (uintptr_t)modInfo.lpBaseOfDll;
	uintptr_t endAddress = startAddress + modInfo.SizeOfImage;

	for ( uintptr_t pCur = startAddress; pCur < endAddress; pCur += sizeof( uintptr_t ) )
		if ( *(uintptr_t*)pCur == (uintptr_t)pointer )
			return (void*)pCur;
	return NULL;
}

template< typename T >
bool WriteMemory( T* dest, T p )
{
	DWORD oldprot;
	if ( !VirtualProtect( dest, sizeof( T ), PAGE_EXECUTE_READWRITE, &oldprot ) )
		return false;

	memcpy( dest, &p, sizeof( T ) );
	DWORD ignored;
	const bool protectionRestored = VirtualProtect( dest, sizeof( T ), oldprot, &ignored ) != FALSE;
	FlushInstructionCache( GetCurrentProcess(), dest, sizeof( T ) );
	return protectionRestored;
}

void AllowBuiltInCheatsForAchievements( const char* executable )
{
	// Both SM executables in Steam build 10392717 contain these three
	// achievement eligibility checks. Preserve the following game-mode tests.
	const auto checks = FindAllFromSignature(
		executable, "48 8D ?? 28 E8 ?? ?? ?? ?? 83 38 00 75 ?? 83 ?? 30 02 00 00 00" );
	if ( checks.size() != 3 )
	{
		Diagnostics::logLine( "Achievement eligibility checks did not match this game build" );
		return;
	}

	for ( void* check : checks )
	{
		auto* cheatBranch = reinterpret_cast< uint16_t* >( static_cast< uint8_t* >( check ) + 12 );
		if ( WriteMemory( cheatBranch, uint16_t( 0x9090 ) ) )
			++g_iCheatPatches;
	}
	Diagnostics::logLine( "Built-in cheat checks updated: %d", g_iCheatPatches );
}

struct SSignatureHit
{
	const char* name;
	void* address;
};
std::vector< SSignatureHit > g_SignatureHits;

void* FindSignatureTracked( const char* pszName, const char* pszSignature )
{
	void* pAddress = FindSignature( g_szExeName, pszSignature );
	g_SignatureHits.push_back( { pszName, pAddress } );
	return pAddress;
}

#ifdef MOD_ACHIEVEMENTS_DEBUG_BRIDGE
std::string BridgeStatus()
{
	CGameEnvSteam* pEnv = reinterpret_cast<CGameEnvSteam*>( g_pGameEnvSteam );
	CUserStats* pStats = pEnv ? pEnv->GetUserStats() : nullptr;
	const int iAchievements = pStats ? pStats->m_AchievementStats.GetAchievementCount() : -1;

	char szHead[768];
	snprintf( szHead, sizeof( szHead ),
		"{\"bridge\":1,\"pid\":%lu,\"exe\":\"%s\",\"game\":\"%s\",\"moduleBase\":\"%p\",\"uptimeSeconds\":%llu,"
		"\"dryRun\":%s,\"cheatPatches\":%d,\"gameEnv\":\"%p\",\"userStats\":\"%p\",\"achievementsLoaded\":%d,",
		GetCurrentProcessId(), g_szExeName,
		g_bUnrestricted ? "moddable" : "vanilla",
		(void*)GetModuleHandleA( g_szExeName ),
		( GetTickCount64() - g_StartTick ) / 1000,
		g_bDryRun ? "true" : "false", g_iCheatPatches,
		g_pGameEnvSteam, (void*)pStats, iAchievements );

	std::string json = szHead;
	json += "\"signatures\":{";
	for ( size_t i = 0; i < g_SignatureHits.size(); ++i )
	{
		char szAddress[32];
		snprintf( szAddress, sizeof( szAddress ), "%p", g_SignatureHits[ i ].address );
		if ( i )
			json += ",";
		json += std::string( "\"" ) + g_SignatureHits[ i ].name + "\":";
		json += g_SignatureHits[ i ].address ? std::string( "\"" ) + szAddress + "\"" : "null";
	}
	json += "}";
	json += ",\"initEntered\":" + std::string( g_bInitializeEntered ? "true" : "false" );
	json += ",\"initMidFired\":" + std::string( g_bInitializeMidFired ? "true" : "false" );
	char szInit[160];
	snprintf( szInit, sizeof( szInit ), ",\"initialize\":\"%p\",\"achievementVtbl\":\"%p\"", g_pInitializeAddress, g_pAchievementVtbl );
	json += szInit;
	json += ",\"ini\":\"" + Bridge::jsonEscape( g_szIniPath ) + "\"";
	json += ",\"logFile\":\"" + Bridge::jsonEscape( g_szLogPath ) + "\"}";
	return json;
}

std::string BridgeAchievements()
{
	CGameEnvSteam* pEnv = reinterpret_cast<CGameEnvSteam*>( g_pGameEnvSteam );
	CUserStats* pStats = pEnv ? pEnv->GetUserStats() : nullptr;
	if ( !pStats )
		return "{\"error\":\"achievement stats are not initialised\"}";

	CAchievementStats& stats = pStats->m_AchievementStats;
	std::string json = "{\"count\":" + std::to_string( stats.GetAchievementCount() ) + ",\"achievements\":[";
	for ( int i = 0; i < stats.GetAchievementCount(); ++i )
	{
		const AchievementEntry_t& entry = stats.GetAchievement( i );
		if ( i )
			json += ",";
		json += "{\"name\":\"" + Bridge::jsonEscape( entry.name ? entry.name : "" ) + "\"";
		json += entry.unlocked ? ",\"unlocked\":true" : ",\"unlocked\":false";
		json += "}";
	}
	json += "]}";
	return json;
}

std::string FindNewestEngineLog()
{
	char szPattern[MAX_PATH];
	GetModuleFileNameA( nullptr, szPattern, MAX_PATH );
	szPattern[MAX_PATH - 1] = '\0';
	for ( int i = 0; i < 2; ++i )
		if ( char* p = strrchr( szPattern, '\\' ) )
			*p = '\0';
	strcat_s( szPattern, "\\Log\\*.log" );

	WIN32_FIND_DATAA findData;
	HANDLE hFind = FindFirstFileA( szPattern, &findData );
	if ( hFind == INVALID_HANDLE_VALUE )
		return "";

	std::string newestPath;
	ULONGLONG newestTime = 0;
	do
	{
		char szPath[MAX_PATH];
		strncpy_s( szPath, szPattern, _TRUNCATE );
		if ( char* p = strrchr( szPath, '\\' ) )
			p[ 1 ] = '\0';
		strcat_s( szPath, findData.cFileName );

		const ULONGLONG timestamp = ( (ULONGLONG)findData.ftLastWriteTime.dwHighDateTime << 32 ) | findData.ftLastWriteTime.dwLowDateTime;
		if ( timestamp >= newestTime )
		{
			newestTime = timestamp;
			newestPath = szPath;
		}
	} while ( FindNextFileA( hFind, &findData ) );
	FindClose( hFind );
	return newestPath;
}

std::string BridgeLog( int lines )
{
	const std::string path = FindNewestEngineLog();
	if ( path.empty() )
		return "{\"error\":\"engine log not found\"}";

	FILE* pFile = nullptr;
	if ( fopen_s( &pFile, path.c_str(), "rb" ) != 0 )
		return "{\"error\":\"engine log could not be opened\"}";

	fseek( pFile, 0, SEEK_END );
	const long size = ftell( pFile );
	const long chunk = size < 131072 ? size : 131072;
	fseek( pFile, size - chunk, SEEK_SET );

	std::string text;
	text.resize( chunk );
	const size_t read = fread( &text[ 0 ], 1, (size_t)chunk, pFile );
	text.resize( read );
	fclose( pFile );

	std::vector< std::string > allLines;
	size_t start = 0;
	while ( start < text.size() )
	{
		size_t end = text.find( '\n', start );
		if ( end == std::string::npos )
			end = text.size();
		std::string line = text.substr( start, end - start );
		if ( !line.empty() && line.back() == '\r' )
			line.pop_back();
		allLines.push_back( line );
		start = end + 1;
	}

	int from = (int)allLines.size() - lines;
	if ( from < 0 )
		from = 0;

	std::string json = "{\"file\":\"" + Bridge::jsonEscape( path ) + "\",\"lines\":[";
	for ( int i = from; i < (int)allLines.size(); ++i )
	{
		if ( i > from )
			json += ",";
		json += "\"" + Bridge::jsonEscape( allLines[ i ] ) + "\"";
	}
	json += "]}";
	return json;
}


void StartDeveloperBridge()
{
	const int iBridgeEnabled = GetPrivateProfileIntA( "Bridge", "Enabled", 0, g_szIniPath );
	const int iBridgePort = GetPrivateProfileIntA( "Bridge", "Port", 8766, g_szIniPath );
	if ( iBridgeEnabled && iBridgePort > 0 && iBridgePort < 65536 )
	{
		Bridge::Context bridgeContext = {};
		bridgeContext.status = BridgeStatus;
		bridgeContext.log = BridgeLog;
		bridgeContext.achievements = BridgeAchievements;
		Bridge::start( (unsigned short)iBridgePort, bridgeContext );
	}
}
#endif

// Entry point
BOOL APIENTRY DllMain( HINSTANCE hModule, DWORD reason, LPVOID lpReserved )
{
	switch ( reason )
	{
	case DLL_PROCESS_ATTACH:
	{
		DisableThreadLibraryCalls( hModule );

		char szExecutableName[MAX_PATH];
		GetModuleFileName( NULL, szExecutableName, MAX_PATH );
		szExecutableName[MAX_PATH - 1] = '\0';
		if ( char* p = strrchr( szExecutableName, '\\' ) ) memmove( szExecutableName, p + 1, strlen( p + 1 ) + 1 );

		g_bUnrestricted = _stricmp( szExecutableName, "SamSM_Unrestricted.exe" ) == 0;
		if ( !g_bUnrestricted && _stricmp( szExecutableName, "SamSM.exe" ) != 0 )
			return FALSE;
		strncpy_s( g_szExeName, szExecutableName, _TRUNCATE );

		// Diagnostics and configuration live next to the game executable
		char szDirectory[MAX_PATH];
		GetModuleFileName( NULL, szDirectory, MAX_PATH );
		if ( char* p = strrchr( szDirectory, '\\' ) ) p[1] = '\0';

		strncpy_s( g_szIniPath, szDirectory, _TRUNCATE ); strcat_s( g_szIniPath, "ModAchievementsEx.ini" );
		strncpy_s( g_szLogPath, szDirectory, _TRUNCATE ); strcat_s( g_szLogPath, "ModAchievementsEx.log" );
		Diagnostics::setLogPath( g_szLogPath );

		g_bDryRun = GetPrivateProfileIntA( "ModAchievements", "DryRun", 0, g_szIniPath ) != 0;
		Diagnostics::logLine( "= ModAchievementsEx attached: exe=%s game=%s dryRun=%d",
			szExecutableName, g_bUnrestricted ? "moddable" : "vanilla", g_bDryRun ? 1 : 0 );

		// conPrintF so we can print stuff to the console
		SeriousEngine::SeriousEngine_conPrintF = reinterpret_cast< decltype( SeriousEngine::SeriousEngine_conPrintF ) >( 
			FindSignatureTracked( "conPrintF", g_bSam4
				? "48 89 54 24 10 4C 89 44 24 18 4C 89 4C 24 20 53 48 83 EC 30 8B D9"
				: "48 89 6C 24 20 57 48 83 EC 20 8B E9" ) );

		CreateAchievementIcon = reinterpret_cast< decltype( CreateAchievementIcon ) >(
			FindSignature( szExecutableName, !g_bSam4 
				? "41 56 41 57 48 83 EC 48 44 8B F9" 
				: "40 56 57 41 56 41 57 48 83 EC 38" ) ); //

		// I hate this but we must
		mem_free = reinterpret_cast< decltype( mem_free ) >(
			FindSignature( szExecutableName, "48 85 C9 0F 84 EC 00 00 00 53" ) );
		mem_alloc = reinterpret_cast< decltype( mem_alloc ) >(
			FindSignature( szExecutableName, "48 89 5C 24 20 57 48 83 EC 20 8B 15" ) );

		// Unrestricted omits the native achievement methods.
		if ( g_bUnrestricted )
		{
			ConstructEngineString = reinterpret_cast< decltype( ConstructEngineString ) >( FindSignature(
				szExecutableName, "40 53 48 83 EC 20 48 8B D9 48 8B CA E8 2F 1D 00 00 48 89 03 48 8B C3 48 83 C4 20 5B C3" ) );
			DestroyEngineString = reinterpret_cast< decltype( DestroyEngineString ) >( FindSignature(
				szExecutableName, "48 8B 09 48 8D 05 ?? ?? ?? ?? 48 3B C8 75 07 FF 0D ?? ?? ?? ?? C3 48 8B 15 ?? ?? ?? ?? E9" ) );
			if ( !ConstructEngineString || !DestroyEngineString || !mem_alloc || !mem_free )
			{
				Diagnostics::logLine( "The moddable game's expected string and allocator functions were not found" );
				return FALSE;
			}

			CGameEnvSteam_InititalizeMidHook = safetyhook::create_mid(
				FindSignature( szExecutableName, "FF 15 ?? ?? ?? ?? 48 8B 08 48 85 C9 0F 84 D9 00 00 00" ),
				CGameEnvSteam_InititalizeMidHookFn );
		}

		// Fix profile-based achievements not unlocking 
		CGameInfo_GetAchievementsStatusHook = safetyhook::create_inline(
			FindSignatureTracked( "CGameInfo::GetAchievementsStatus", "40 53 48 83 EC 20 48 8B D9 E8 ?? ?? ?? ?? 85 C0 75 3B" ),
			CGameInfo_GetAchievementsStatusHookFn );
		AllowBuiltInCheatsForAchievements( szExecutableName );

		/*
		UserAwardAchievement(CUserIndex const&, char const*)
		UserSetAchievementProgress(CUserIndex const&, char const*, int, int)
		UserGetAchievementInfos(CUserIndex const&, CStaticStackArray<CAchievementInfo>*)
		CacheUserAchievementInfos(CUserIndex const&)
		RecognizeAchievementName(char const*)
		LeaderboardEnumerate()
		LeaderboardWrite(CUserIndex const&, char const*, CStringValueMap const&, int)
		LeaderboardGetWriteStatus(int)
		LeaderboardPrepareReading(CUserIndex const&, char const*, LeaderboardReadMethod, CString const*, int)
		LeaderboardGetUserRow()
		LeaderboardGetNumRows()
		LeaderboardGetRow(int)
		LeaderboardIsReading()
		LeaderboardReadHasFailed()
		*/

		void* pInitialize = FindSignatureTracked( "CGameEnvSteam::Initialize", "48 89 5C 24 10 48 89 74 24 18 55 57 41 56 48 8D 6C 24 90 48 81 EC 70 01 00 00" );
		void* pInitializeVtblPos = pInitialize ? FindPointer( szExecutableName, pInitialize ) : NULL;
		#ifdef MOD_ACHIEVEMENTS_DEBUG_BRIDGE
		if ( pInitialize )
#else
		if ( pInitialize && g_bUnrestricted )
#endif
		{
			g_pInitializeAddress = pInitialize;
			CGameEnvSteam_InitializeHook = safetyhook::create_mid( pInitialize, CGameEnvSteam_InitializeHookFn );
			if ( !CGameEnvSteam_InitializeHook )
				Diagnostics::logLine( "CGameEnvSteam::Initialize entry hook failed" );
		}
		if ( g_bUnrestricted && pInitializeVtblPos )
		{
			uintptr_t* pGetCapabilitiesVtblPos = reinterpret_cast<uintptr_t*>( reinterpret_cast<uintptr_t>(pInitializeVtblPos) + ( 3 * sizeof( uintptr_t ) ) );
			Original_GetCapabilities = reinterpret_cast< decltype( Original_GetCapabilities ) >( *pGetCapabilitiesVtblPos );
			WriteMemory( pGetCapabilitiesVtblPos, reinterpret_cast<uintptr_t>( &GetCapabilities ) );
			Diagnostics::logLine( "GetCapabilities vtable slot patched, original=%p", (void*)Original_GetCapabilities );
		}
		else if ( g_bUnrestricted )
		{
			Diagnostics::logLine( "CGameEnvSteam::Initialize not found, GetCapabilities left untouched" );
		}

		// I needed a non-version specific way of getting the vtable positions on all 8 versions (6 samfusion + 2 sam4)
		void* pGetDesiredLanguage = FindSignatureTracked( "CGameEnvSteam::GetDesiredLanguage", !g_bSam4
			? "40 53 48 83 EC 20 48 8B DA FF 15 ?? ?? ?? ?? 48 8B C8"
			: "40 53 48 83 EC 20 48 8D 0D ?? ?? ?? ?? 48 8B DA FF 15 ?? ?? ?? ?? 48 8B 08" );
		void* pGetDesiredLanguageVtblPos = pGetDesiredLanguage ? FindPointer( szExecutableName, pGetDesiredLanguage ) : NULL;
		if ( pGetDesiredLanguageVtblPos && g_bUnrestricted )
		{
			uintptr_t* pAwardAchievementVtblPos = reinterpret_cast<uintptr_t*>( reinterpret_cast<uintptr_t>( pGetDesiredLanguageVtblPos ) + ( 9 * sizeof( uintptr_t ) ) );
			WriteMemory( pAwardAchievementVtblPos + 0, reinterpret_cast<uintptr_t>( &UserAwardAchievement ) );
			WriteMemory( pAwardAchievementVtblPos + 1, reinterpret_cast<uintptr_t>( &UserSetAchievementProgress ) ); // Serious Sam 4 doesn't even have achievement progress code!
			WriteMemory( pAwardAchievementVtblPos + 2, reinterpret_cast<uintptr_t>( &UserGetAchievementInfos ) );
			WriteMemory( pAwardAchievementVtblPos + 4, reinterpret_cast<uintptr_t>( &RecognizeAchievementName ) );
			g_pAchievementVtbl = pAwardAchievementVtblPos;
			Diagnostics::logLine( "achievement vtable entries patched at %p", (void*)pAwardAchievementVtblPos );
		}
		else if ( g_bUnrestricted )
		{
			Diagnostics::logLine( "GetDesiredLanguage not found, achievement vtable left untouched" );
		}
		else if ( g_bDryRun && pGetDesiredLanguageVtblPos )
		{
			auto* awardSlot = static_cast< uintptr_t* >( pGetDesiredLanguageVtblPos ) + 9;
			WriteMemory( awardSlot, reinterpret_cast< uintptr_t >( &ObserveVanillaAward ) );
		}





		break;
	}
	case DLL_PROCESS_DETACH:
	case DLL_THREAD_ATTACH:
	case DLL_THREAD_DETACH:
		break;
	}

	return TRUE;
}
