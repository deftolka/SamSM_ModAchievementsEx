#include <Windows.h>
#include <stdio.h>
#include <string.h>

// Exported as data: the game (and DLC unlockers) read this pointer directly.
extern "C" void* g_pSteamClientGameServer = nullptr;

static HMODULE g_hOriginal = nullptr;
static HMODULE g_hPayload = nullptr;

static void AppendLog( const char* pszText )
{
	char szPath[MAX_PATH];
	GetModuleFileNameA( nullptr, szPath, MAX_PATH );
	szPath[MAX_PATH - 1] = '\0';
	if ( char* p = strrchr( szPath, '\\' ) )
		p[1] = '\0';
	strcat_s( szPath, "steam_api64_proxy.log" );

	FILE* pFile = nullptr;
	if ( fopen_s( &pFile, szPath, "a" ) == 0 )
	{
		SYSTEMTIME st;
		GetLocalTime( &st );
		fprintf( pFile, "[%02u:%02u:%02u] %s\n", st.wHour, st.wMinute, st.wSecond, pszText );
		fclose( pFile );
	}
}

static void LoadOriginal()
{
	if ( !g_hOriginal )
		g_hOriginal = LoadLibraryA( "steam_api64_o.dll" );

	if ( !g_hOriginal )
	{
		AppendLog( "FATAL: steam_api64_o.dll could not be loaded (original DLL must sit next to the proxy)" );
		return;
	}

	void** ppReal = reinterpret_cast<void**>( GetProcAddress( g_hOriginal, "g_pSteamClientGameServer" ) );
	if ( ppReal )
		g_pSteamClientGameServer = *ppReal;
}

static void LoadPayload()
{
	if ( g_hPayload )
		return;

	g_hPayload = LoadLibraryA( "ModAchievementsEx.dll" );
	if ( !g_hPayload )
	{
		char szMessage[128];
		sprintf_s( szMessage, "ModAchievementsEx.dll not loaded (error %lu), running vanilla steam_api64", GetLastError() );
		AppendLog( szMessage );
	}
}

BOOL APIENTRY DllMain( HMODULE hModule, DWORD reason, LPVOID )
{
	if ( reason == DLL_PROCESS_ATTACH )
	{
		DisableThreadLibraryCalls( hModule );
		LoadOriginal();
		LoadPayload();
	}
	return TRUE;
}
